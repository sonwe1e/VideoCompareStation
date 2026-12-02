pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."
import "FocusRing.js" as FocusRing

// One A/B/diff picture pane of the image workspace: the fit/true-size image, the source and
// difference identity plates, the marquee and crop overlays, and the hover/probe readout.
// Extracted from ImageWorkspace.qml; the `workspace` pointer replaces the workspace root id
// and `commandHud` replaces the one stage-local id the crop bar used to read.
Item {
    id: viewport

    // The enclosing workspace root. This component used to be an inline component of
    // ImageWorkspace.qml, so it read the root id directly; a separate file needs a pointer.
    // Untyped like ImageWorkspaceShortcuts' `workspace`: naming the type would make the two
    // components type-cyclic.
    required property var workspace
    // The stage's floating view-command HUD. The crop action bar keeps itself above it so
    // the bar's left chips never disappear under the HUD.
    required property Item commandHud

    required property int slot
    property string imageUrl: ""
    property string label: ""
    property string title: ""
    property string titlePath: ""
    property point dragStart: Qt.point(0, 0)
    property bool dragActive: false
    property point pressStart: Qt.point(0, 0)
    property bool marqueeActive: false
    property bool suppressClickAfterMarquee: false
    property point marqueeStart: Qt.point(0, 0)
    property point marqueeCurrent: Qt.point(0, 0)
    // Step-3 crop selection drag (edit mode only; left button, no modifier).
    property bool cropActive: false
    property point cropStart: Qt.point(0, 0)
    property point cropCurrent: Qt.point(0, 0)
    readonly property bool isCropTarget: viewport.workspace.editModeActive && (viewport.slot === (viewport.workspace.editSourceSlot >= 0 ? viewport.workspace.editSourceSlot : viewport.workspace.editDisplayedSlot())) && (viewport.workspace.editTool === "crop" || viewport.workspace.editTool === "mosaic" || viewport.workspace.editTool === "smart_select")
    // Annotation drag gesture (select tool) and the text-click guard.
    property bool annotationDragActive: false

    // Assistive technology gets nothing from a bare Item, and this pane is the main content
    // surface, so it announces itself: which pane it is, what it currently shows, and the fit
    // state a sighted user reads off the picture itself. The three strings are plain properties
    // so a contract case can assert them without reaching into attached-property internals.
    readonly property string slotName: viewport.slot === 3 ? qsTr("对比视图 B") : viewport.slot === 4 ? qsTr("差异视图") : qsTr("主视图 A")
    readonly property string accessibleName: viewport.title.length > 0 ? qsTr("%1 · %2").arg(viewport.slotName).arg(viewport.title) : viewport.slotName
    readonly property string accessibleDescription: {
        if (viewport.imageUrl.length === 0)
            return qsTr("尚无图像");
        if (!previewImage || previewImage.status !== Image.Ready)
            return qsTr("图像尚未就绪");
        return qsTr("已载入图像，缩放 %1").arg(viewport.workspace.imageScaleLabel(previewImage));
    }
    Accessible.role: Accessible.Pane
    Accessible.name: viewport.accessibleName
    Accessible.description: viewport.accessibleDescription

    readonly property alias image: previewImage

    function refreshHover() {
        if (viewport.visible && viewportMouseArea.containsMouse)
            viewport.workspace.applyHover(viewport, viewportMouseArea.mouseX, viewportMouseArea.mouseY, viewport.slot);
    }

    onVisibleChanged: Qt.callLater(viewport.refreshHover)
    onSlotChanged: Qt.callLater(viewport.refreshHover)

    clip: true

    Rectangle {
        anchors.fill: parent
        color: Theme.canvas
        visible: viewport.workspace.backgroundMode === 0
    }
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: viewport.workspace.backgroundMode === 2
    }
    Rectangle {
        anchors.fill: parent
        color: "white"
        visible: viewport.workspace.backgroundMode === 3
    }
    CheckerboardBackground {
        anchors.fill: parent
        visible: viewport.workspace.backgroundMode === 1
    }
    Rectangle {
        anchors.fill: parent
        color: "transparent"
        border.color: Theme.border
        border.width: 1
        radius: Theme.radiusSubtle
    }

    Image {
        id: previewImage

        objectName: "imageViewport-" + viewport.slot
        readonly property real fitScale: viewport.workspace.imageFitScale(viewport.width, viewport.height, sourceSize.width, sourceSize.height)
        readonly property real trueSizeScale: viewport.workspace.imageTrueSizeScale()
        readonly property real effectiveBaseScale: viewport.workspace.trueSize ? trueSizeScale : fitScale
        readonly property real drawWidth: sourceSize.width * effectiveBaseScale * viewport.workspace.zoom
        readonly property real drawHeight: sourceSize.height * effectiveBaseScale * viewport.workspace.zoom
        x: viewport.workspace.imageDrawEdge(viewport.width, drawWidth, viewport.workspace.imageReview ? viewport.workspace.imageReview.panX : 0.5)
        y: viewport.workspace.imageDrawEdge(viewport.height, drawHeight, viewport.workspace.imageReview ? viewport.workspace.imageReview.panY : 0.5)
        width: drawWidth
        height: drawHeight
        source: viewport.imageUrl
        fillMode: Image.Stretch
        asynchronous: false
        cache: false
        smooth: viewport.workspace.imageUsesSmoothSampling(previewImage)
        // Coalesce geometry updates so a stationary pointer still describes the pixel
        // currently underneath it after zoom, pan, crop, rotate or undo.
        onXChanged: Qt.callLater(viewport.refreshHover)
        onYChanged: Qt.callLater(viewport.refreshHover)
        onWidthChanged: Qt.callLater(viewport.refreshHover)
        onHeightChanged: Qt.callLater(viewport.refreshHover)
        onSourceSizeChanged: Qt.callLater(viewport.refreshHover)
        onStatusChanged: Qt.callLater(viewport.refreshHover)
        onSourceChanged: {
            if (viewport.workspace.hoverPoint && viewport.workspace.hoverPoint.sourceSlot === viewport.slot)
                viewport.workspace.clearImageHover();
            Qt.callLater(viewport.refreshHover);
        }
    }

    ImagePixelGrid {
        objectName: "imagePixelGrid-" + viewport.slot
        pixelGridEnabled: viewport.workspace.pixelGridEnabled
        imageItem: previewImage
        viewportItem: viewport
    }

    // Source identity on the canvas is one quiet pill - the slot's letter badge plus the
    // file name, the same language the video stage's source pills already use. The
    // size/format/alpha/viewing-path line that used to sit under the name had three other
    // homes (source strip, probe readout, inspector); the canvas stops repeating it over
    // the material, and a hover still reveals the full path.
    Rectangle {
        id: canvasIdentityPill

        visible: (viewport.slot === 2 || viewport.slot === 3) && viewport.title.length > 0
        readonly property bool isSecondary: viewport.slot === 3
        readonly property color badgeGround: isSecondary ? Theme.sourceBBackground : Theme.sourceABackground
        readonly property color badgeInk: isSecondary ? Theme.sourceB : Theme.sourceA
        // The plate hugs the file name (18 px badge column + end insets) and only elides
        // once the name outgrows the panel or the 280 px cap.
        width: Math.min(280, Math.max(80, viewport.width - 24), canvasPillName.implicitWidth + 44)
        height: canvasPillBadge.height + 10
        radius: Theme.radiusSmall
        color: Theme.stageLabel
        border.width: 1
        border.color: Theme.stageLabelBorder
        anchors {
            top: parent.top
            left: parent.left
            margins: 10
        }

        Rectangle {
            id: canvasPillBadge

            width: 18
            height: 18
            radius: Theme.radiusMicro
            // The badge carries the slot's identity colour (dark source ground, source
            // letter); the plate body stays neutral, matching the source chip language.
            color: canvasIdentityPill.badgeGround
            anchors {
                left: parent.left
                leftMargin: 6
                verticalCenter: parent.verticalCenter
            }

            Text {
                anchors.centerIn: parent
                text: canvasIdentityPill.isSecondary ? "B" : "A"
                color: canvasIdentityPill.badgeInk
                font.pixelSize: Theme.fontSecondary
                font.weight: Font.Bold
            }
        }

        Text {
            id: canvasPillName

            objectName: "imageViewportTitle-" + viewport.slot
            text: viewport.title
            color: Theme.primaryText
            font.pixelSize: Theme.fontSecondary
            elide: Text.ElideMiddle
            anchors {
                left: parent.left
                leftMargin: 30
                right: parent.right
                rightMargin: 10
                verticalCenter: parent.verticalCenter
            }

            HoverHandler {
                id: canvasPillNameHover
            }

            VcsToolTip {
                visible: canvasPillNameHover.hovered && viewport.titlePath.length > 0
                text: viewport.titlePath
            }
        }
    }

    // The difference canvas keeps its one short line (mode + peak + resampling warning):
    // the full metric table lives in the inspector, so the long sentence no longer parks
    // itself over the middle of the picture. Source viewports (slots 2/3) use the identity
    // pill above instead of this plate.
    Rectangle {
        visible: viewport.slot !== 2 && viewport.slot !== 3 && viewport.label.length > 0
        width: Math.min(viewportLabelColumn.implicitWidth + 18, Math.max(200, viewport.width - 60))
        height: viewportLabelColumn.implicitHeight + 12
        radius: Theme.radiusSmall
        color: Theme.stageLabel
        border.width: 1
        border.color: Theme.stageLabelBorder
        anchors {
            top: parent.top
            left: parent.left
            margins: 10
        }

        Column {
            id: viewportLabelColumn

            spacing: 2
            anchors.centerIn: parent

            Text {
                visible: viewport.label.length > 0
                text: viewport.label
                color: Theme.mutedText
                font.pixelSize: Theme.fontCaption
                elide: Text.ElideRight
                width: Math.min(implicitWidth, Math.max(160, viewport.width - 76))
            }
        }
    }

    Item {
        id: syncedCrosshair
        objectName: "syncedCrosshair-" + viewport.slot
        anchors.fill: parent
        // Side-by-side keeps the mirrored reticle pair; mode 0 shows the hovered pane's
        // own crosshair; the difference viewport (slot 4) gets the same crosshair in the
        // diff modes so the probe coordinate stays visible while reading the difference.
        visible: Boolean(viewport.workspace.hoverPoint && previewImage.status === Image.Ready && ((viewport.workspace.compareMode === 1 && viewport.workspace.hasPair) || (viewport.workspace.compareMode === 0 && isHoveredSource) || (viewport.slot === 4 && viewport.workspace.diffModeActive && isHoveredSource)))
        z: 15

        readonly property real targetX: viewport.workspace.hoverPoint ? previewImage.x + viewport.workspace.hoverPoint.normX * previewImage.width : 0
        readonly property real targetY: viewport.workspace.hoverPoint ? previewImage.y + viewport.workspace.hoverPoint.normY * previewImage.height : 0
        readonly property bool isHoveredSource: Boolean(viewport.workspace.hoverPoint && viewport.workspace.hoverPoint.sourceSlot === viewport.slot)
        readonly property real imageLeft: Math.max(0, previewImage.x)
        readonly property real imageTop: Math.max(0, previewImage.y)
        readonly property real imageRight: Math.min(viewport.width, previewImage.x + previewImage.width)
        readonly property real imageBottom: Math.min(viewport.height, previewImage.y + previewImage.height)
        readonly property var cardSample: viewport.workspace.crosshairSampleForSlot(viewport.slot)

        // Vertical hairline
        Rectangle {
            objectName: "imageCrosshairVertical-" + viewport.slot
            x: Math.round(syncedCrosshair.targetX)
            y: syncedCrosshair.imageTop
            width: 1
            height: Math.max(0, syncedCrosshair.imageBottom - syncedCrosshair.imageTop)
            color: syncedCrosshair.isHoveredSource ? Theme.probeLineMuted : Theme.probeLine

            Rectangle {
                x: -1
                width: parent.width + 2
                height: parent.height
                z: -1
                color: Theme.probeHalo
            }
        }

        // Horizontal hairline
        Rectangle {
            objectName: "imageCrosshairHorizontal-" + viewport.slot
            x: syncedCrosshair.imageLeft
            y: Math.round(syncedCrosshair.targetY)
            width: Math.max(0, syncedCrosshair.imageRight - syncedCrosshair.imageLeft)
            height: 1
            color: syncedCrosshair.isHoveredSource ? Theme.probeLineMuted : Theme.probeLine

            Rectangle {
                y: -1
                width: parent.width
                height: parent.height + 2
                z: -1
                color: Theme.probeHalo
            }
        }

        // Synced target reticle (shown on the mirror/other viewport)
        Rectangle {
            visible: !syncedCrosshair.isHoveredSource
            x: Math.round(syncedCrosshair.targetX - 9)
            y: Math.round(syncedCrosshair.targetY - 9)
            width: 18
            height: 18
            radius: Theme.radiusMedium
            color: "transparent"
            border.color: Theme.probe
            border.width: 1.5
        }

        Rectangle {
            visible: !syncedCrosshair.isHoveredSource
            x: Math.round(syncedCrosshair.targetX - 2)
            y: Math.round(syncedCrosshair.targetY - 2)
            width: 4
            height: 4
            radius: Theme.radiusNano
            color: Theme.probe
        }

        // The active single-image pane (and the difference viewport) names the pixel
        // under the probe. Side-by-side shows BOTH panes' cards: each names its own
        // side's original, so an asymmetric pair reads as two different (individually
        // correct) numbers instead of one pane staying unlabelled. P flips the card
        // between "(x, y)" and the detailed original-pixel readout with a swatch.
        Rectangle {
            objectName: "imageCrosshairCoordinates-" + viewport.slot
            visible: viewport.workspace.hoverPoint !== null && (viewport.workspace.compareMode === 1 || !syncedCrosshair.isHoveredSource || viewport.workspace.compareMode === 0 || viewport.slot === 4)
            x: Math.min(viewport.width - width - 8, Math.max(8, Math.round(syncedCrosshair.targetX + 12)))
            y: Math.min(viewport.height - height - 8, Math.max(8, Math.round(syncedCrosshair.targetY + 12)))
            width: coordCardRow.implicitWidth + 10
            height: viewport.workspace.crosshairVerbose ? 24 : 18
            radius: Theme.radiusMicro
            color: Theme.oscGlass
            border.color: Theme.probe
            border.width: 1

            Row {
                id: coordCardRow

                spacing: Theme.spaceMicro
                anchors.centerIn: parent

                Rectangle {
                    visible: viewport.workspace.crosshairVerbose && syncedCrosshair.cardSample !== null
                    width: 14
                    height: 14
                    radius: Theme.radiusNano
                    color: syncedCrosshair.cardSample ? Qt.rgba(syncedCrosshair.cardSample.r / 255, syncedCrosshair.cardSample.g / 255, syncedCrosshair.cardSample.b / 255, 1) : "transparent"
                    border.width: 1
                    border.color: Theme.probe
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    id: coordText
                    objectName: "imageCrosshairCoordinateText-" + viewport.slot
                    text: {
                        if (!viewport.workspace.hoverPoint)
                            return "";
                        const coords = "%1, %2".arg(Math.floor(viewport.workspace.hoverPoint.normX * previewImage.sourceSize.width)).arg(Math.floor(viewport.workspace.hoverPoint.normY * previewImage.sourceSize.height));
                        if (!viewport.workspace.crosshairVerbose || !syncedCrosshair.cardSample)
                            return coords;
                        // Detailed values name the sample's identity: the side's own
                        // original, or an observation value that a channel view converted.
                        // The numbers follow the status bar's integer/float switch, and a
                        // pixel the alpha threshold hides says so instead of looking like
                        // a value the filter changed.
                        const s = syncedCrosshair.cardSample;
                        return "%1 · %2 · R %3 G %4 B %5 A %6 · α %7%%8".arg(viewport.workspace.crosshairCardLabel(viewport.slot, s)).arg(coords).arg(viewport.workspace.channelText(s.r)).arg(viewport.workspace.channelText(s.g)).arg(viewport.workspace.channelText(s.b)).arg(viewport.workspace.channelText(s.a)).arg(s.alphaPercent).arg(s.alphaHidden === true ? qsTr(" · 已被当前 Alpha 阈值隐藏") : "");
                    }
                    color: Theme.probe
                    font.pixelSize: Theme.fontCaption
                    font.family: Theme.fontFamilyMono
                    font.weight: Font.Bold
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        // Subtle center pip for the hovered viewport
        Rectangle {
            visible: syncedCrosshair.isHoveredSource
            x: Math.round(syncedCrosshair.targetX - 2)
            y: Math.round(syncedCrosshair.targetY - 2)
            width: 4
            height: 4
            radius: Theme.radiusNano
            color: Theme.probePip
        }
    }

    // IMG-10: the pointer carries the brush's own footprint while a drawing tool is
    // armed. The slider states a number; the ring shows what that number will cover,
    // which is the difference between "line width 24" and knowing it will swallow the
    // detail the user is about to paint over. Radius is the stroke half-width in image
    // pixels, scaled by the same zoom the drawn image uses, so the ring matches the
    // stroke exactly at every zoom level.
    //
    // It is a ring, not a filled disc: a filled disc would hide the pixels the user is
    // aiming at. A 1 px inner line keeps the exact edge readable when the diameter drops
    // under a few pixels (the halos alone would smear into a blob).
    Item {
        id: brushCursor

        objectName: "imageBrushCursor-" + viewport.slot
        visible: viewport.workspace.editModeActive && viewport.workspace.isBrushArmedTool(viewport.workspace.editTool) && Boolean(viewport.workspace.hoverPoint) && viewport.workspace.hoverPoint.sourceSlot === viewport.slot && previewImage.status === Image.Ready && brushStrokeDiameter > 1
        z: 24

        // The drawn stroke width in image pixels, mapped through the same base scale
        // the image itself uses (fit or true size), so the ring and the stroke agree.
        readonly property real brushStrokeDiameter: viewport.workspace.editModeActive ? Math.max(1, viewport.workspace.brushWidth) * previewImage.effectiveBaseScale * viewport.workspace.zoom : 0
        readonly property real ringCenterX: viewport.workspace.hoverPoint ? previewImage.x + viewport.workspace.hoverPoint.normX * previewImage.width : 0
        readonly property real ringCenterY: viewport.workspace.hoverPoint ? previewImage.y + viewport.workspace.hoverPoint.normY * previewImage.height : 0
        readonly property real ringRadius: Math.max(2, brushStrokeDiameter / 2)
        width: ringRadius * 2 + 6
        height: ringRadius * 2 + 6
        x: Math.round(ringCenterX - width / 2)
        y: Math.round(ringCenterY - height / 2)

        // Dark halo first: it is what keeps a white ring legible over a bright patch,
        // the same pairing the crosshair hairlines use.
        Rectangle {
            anchors.centerIn: parent
            width: brushCursor.ringRadius * 2 + 4
            height: brushCursor.ringRadius * 2 + 4
            radius: brushCursor.ringRadius + 2
            color: "transparent"
            border.width: 3
            border.color: Theme.brushCursorRingHalo
        }

        Rectangle {
            anchors.centerIn: parent
            width: brushCursor.ringRadius * 2
            height: brushCursor.ringRadius * 2
            radius: brushCursor.ringRadius
            color: "transparent"
            border.width: 1
            border.color: Theme.brushCursorRing
        }

        // Center dot: the stroke's centre, so a wide ring still marks the exact pixel
        // the stroke is anchored on.
        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: 2
            radius: Theme.radiusHairline
            color: Theme.brushCursorRing
        }
    }

    ImageMarqueeRect {
        active: viewport.marqueeActive
        start: viewport.marqueeStart
        current: viewport.marqueeCurrent
    }

    // Generic rect drag for one-shot tools (fill, clear, rect, arrow)
    Rectangle {
        id: genericRectDrag
        objectName: "imageGenericRect-" + viewport.slot
        visible: viewport.cropActive && !viewport.isCropTarget
        z: 26
        x: Math.min(viewport.cropStart.x, viewport.cropCurrent.x)
        y: Math.min(viewport.cropStart.y, viewport.cropCurrent.y)
        width: Math.abs(viewport.cropCurrent.x - viewport.cropStart.x)
        height: Math.abs(viewport.cropCurrent.y - viewport.cropStart.y)
        color: Theme.cropFill
        border.color: Theme.cropBorder
        border.width: 1
    }

    // Comprehensive crop overlay with dark scrim, 8 drag handles, move pan, and mini action bar
    Item {
        id: cropOverlay
        objectName: "imageCropOverlay-" + viewport.slot
        anchors.fill: parent
        z: 28
        visible: viewport.isCropTarget && (viewport.cropActive || viewport.workspace.cropSelection !== null)

        property string activeDragMode: ""
        property point dragStartViewPoint: Qt.point(0, 0)
        property var initialCropSelection: null

        readonly property bool hasSelection: viewport.workspace.cropSelection !== null
        readonly property bool isDraggingNew: viewport.cropActive
        readonly property real imgScale: (previewImage && previewImage.sourceSize.width > 0) ? (previewImage.width / previewImage.sourceSize.width) : 1
        readonly property real imgLeft: previewImage ? previewImage.x : 0
        readonly property real imgTop: previewImage ? previewImage.y : 0
        readonly property real imgRight: previewImage ? (previewImage.x + previewImage.width) : 0
        readonly property real imgBottom: previewImage ? (previewImage.y + previewImage.height) : 0

        readonly property real boxLeft: isDraggingNew ? Math.min(viewport.cropStart.x, viewport.cropCurrent.x) : (hasSelection ? (previewImage.x + viewport.workspace.cropSelection.x * imgScale) : 0)
        readonly property real boxTop: isDraggingNew ? Math.min(viewport.cropStart.y, viewport.cropCurrent.y) : (hasSelection ? (previewImage.y + viewport.workspace.cropSelection.y * imgScale) : 0)
        readonly property real boxWidth: isDraggingNew ? Math.abs(viewport.cropCurrent.x - viewport.cropStart.x) : (hasSelection ? (viewport.workspace.cropSelection.width * imgScale) : 0)
        readonly property real boxHeight: isDraggingNew ? Math.abs(viewport.cropCurrent.y - viewport.cropStart.y) : (hasSelection ? (viewport.workspace.cropSelection.height * imgScale) : 0)

        function beginCropDrag(mode, mouseViewX, mouseViewY) {
            if (!viewport.workspace.cropSelection || !previewImage)
                return;
            activeDragMode = mode;
            dragStartViewPoint = Qt.point(mouseViewX, mouseViewY);
            initialCropSelection = {
                "x": Number(viewport.workspace.cropSelection.x),
                "y": Number(viewport.workspace.cropSelection.y),
                "width": Number(viewport.workspace.cropSelection.width),
                "height": Number(viewport.workspace.cropSelection.height)
            };
        }

        function applyCropDrag(mode, mouseViewX, mouseViewY) {
            if (!initialCropSelection || !previewImage || !viewport.workspace.imageEdit)
                return;
            const mapped = viewport.workspace.mapToImage(viewport, mouseViewX, mouseViewY);
            const startMapped = viewport.workspace.mapToImage(viewport, dragStartViewPoint.x, dragStartViewPoint.y);
            if (!mapped || !startMapped)
                return;
            const imgW = Number(viewport.workspace.imageEdit.imageWidth);
            const imgH = Number(viewport.workspace.imageEdit.imageHeight);
            const deltaX = Math.round(mapped.x - startMapped.x);
            const deltaY = Math.round(mapped.y - startMapped.y);

            if (mode === "move") {
                const newX = Math.max(0, Math.min(imgW - initialCropSelection.width, initialCropSelection.x + deltaX));
                const newY = Math.max(0, Math.min(imgH - initialCropSelection.height, initialCropSelection.y + deltaY));
                viewport.workspace.cropSelection = {
                    "x": newX,
                    "y": newY,
                    "width": initialCropSelection.width,
                    "height": initialCropSelection.height,
                    "fromX": newX,
                    "fromY": newY,
                    "toX": newX + initialCropSelection.width,
                    "toY": newY + initialCropSelection.height
                };
                return;
            }

            let x0 = initialCropSelection.x;
            let y0 = initialCropSelection.y;
            let x1 = initialCropSelection.x + initialCropSelection.width;
            let y1 = initialCropSelection.y + initialCropSelection.height;

            if (mode.indexOf("l") !== -1)
                x0 = Math.max(0, Math.min(initialCropSelection.x + initialCropSelection.width - 2, initialCropSelection.x + deltaX));
            if (mode.indexOf("r") !== -1)
                x1 = Math.min(imgW, Math.max(initialCropSelection.x + 2, initialCropSelection.x + initialCropSelection.width + deltaX));
            if (mode.indexOf("t") !== -1)
                y0 = Math.max(0, Math.min(initialCropSelection.y + initialCropSelection.height - 2, initialCropSelection.y + deltaY));
            if (mode.indexOf("b") !== -1)
                y1 = Math.min(imgH, Math.max(initialCropSelection.y + 2, initialCropSelection.y + initialCropSelection.height + deltaY));

            // A locked ratio follows the dragged edge pair: left/right drags lead with
            // the width, top/bottom and corners with the larger intent (width).
            const ratioShaped = viewport.workspace.cropSelectionWithRatio(x0, y0, Math.max(2, x1 - x0), Math.max(2, y1 - y0), mode.indexOf("l") !== -1 || mode.indexOf("r") !== -1 || Math.abs(x1 - x0) >= Math.abs(y1 - y0));
            viewport.workspace.cropSelection = {
                "x": ratioShaped.x,
                "y": ratioShaped.y,
                "width": ratioShaped.width,
                "height": ratioShaped.height,
                "fromX": ratioShaped.x,
                "fromY": ratioShaped.y,
                "toX": ratioShaped.x + ratioShaped.width,
                "toY": ratioShaped.y + ratioShaped.height
            };
        }

        function endCropDrag() {
            activeDragMode = "";
            initialCropSelection = null;
        }

        // Top Scrim: strictly bounded within the image above the crop box
        Rectangle {
            objectName: "imageCropScrimTop-" + viewport.slot
            visible: cropOverlay.boxWidth > 2 && cropOverlay.boxHeight > 2
            x: cropOverlay.imgLeft
            y: cropOverlay.imgTop
            width: Math.max(0, cropOverlay.imgRight - cropOverlay.imgLeft)
            height: Math.max(0, cropOverlay.boxTop - cropOverlay.imgTop)
            color: Theme.cropScrim
        }
        // Bottom Scrim: strictly bounded within the image below the crop box
        Rectangle {
            objectName: "imageCropScrimBottom-" + viewport.slot
            visible: cropOverlay.boxWidth > 2 && cropOverlay.boxHeight > 2
            x: cropOverlay.imgLeft
            y: cropOverlay.boxTop + cropOverlay.boxHeight
            width: Math.max(0, cropOverlay.imgRight - cropOverlay.imgLeft)
            height: Math.max(0, cropOverlay.imgBottom - (cropOverlay.boxTop + cropOverlay.boxHeight))
            color: Theme.cropScrim
        }
        // Left Scrim: strictly bounded within the image on the left side of the crop box
        Rectangle {
            objectName: "imageCropScrimLeft-" + viewport.slot
            visible: cropOverlay.boxWidth > 2 && cropOverlay.boxHeight > 2
            x: cropOverlay.imgLeft
            y: cropOverlay.boxTop
            width: Math.max(0, cropOverlay.boxLeft - cropOverlay.imgLeft)
            height: Math.max(0, cropOverlay.boxHeight)
            color: Theme.cropScrim
        }
        // Right Scrim: strictly bounded within the image on the right side of the crop box
        Rectangle {
            objectName: "imageCropScrimRight-" + viewport.slot
            visible: cropOverlay.boxWidth > 2 && cropOverlay.boxHeight > 2
            x: cropOverlay.boxLeft + cropOverlay.boxWidth
            y: cropOverlay.boxTop
            width: Math.max(0, cropOverlay.imgRight - (cropOverlay.boxLeft + cropOverlay.boxWidth))
            height: Math.max(0, cropOverlay.boxHeight)
            color: Theme.cropScrim
        }

        // The Crop Bounding Box Item
        Item {
            id: cropBoxItem
            x: Math.round(cropOverlay.boxLeft)
            y: Math.round(cropOverlay.boxTop)
            width: Math.round(cropOverlay.boxWidth)
            height: Math.round(cropOverlay.boxHeight)
            visible: cropOverlay.boxWidth > 2 && cropOverlay.boxHeight > 2

            // Preserved objectName for backwards compatibility
            Rectangle {
                id: cropRect
                objectName: "imageCropRect-" + viewport.slot
                anchors.fill: parent
                color: cropOverlay.isDraggingNew ? Theme.cropFill : "transparent"
                border.color: Theme.cropBoxBorder
                border.width: 1.5

                // Outer dark border to ensure contrast on white pictures
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -1
                    z: -1
                    color: "transparent"
                    border.color: Theme.cropBoxHalo
                    border.width: 1
                }
            }

            // Rule-of-Thirds Grid
            Item {
                id: ruleOfThirdsGrid
                anchors.fill: parent
                visible: parent.width > 36 && parent.height > 36

                Rectangle {
                    x: 0
                    y: Math.round(parent.height / 3)
                    width: parent.width
                    height: 1
                    color: Theme.cropGridLine
                }
                Rectangle {
                    x: 0
                    y: Math.round(parent.height * 2 / 3)
                    width: parent.width
                    height: 1
                    color: Theme.cropGridLine
                }
                Rectangle {
                    x: Math.round(parent.width / 3)
                    y: 0
                    width: 1
                    height: parent.height
                    color: Theme.cropGridLine
                }
                Rectangle {
                    x: Math.round(parent.width * 2 / 3)
                    y: 0
                    width: 1
                    height: parent.height
                    color: Theme.cropGridLine
                }
            }

            // Center Move Area (visual anchor & contract compatibility)
            Item {
                id: cropMoveArea
                objectName: "imageCropMoveArea-" + viewport.slot
                anchors.fill: parent
                anchors.margins: 10
            }

            // 8 Drag Handles (only in established selection mode)
            CropHandle {
                objectName: "imageCropHandle-tl-" + viewport.slot
                handleMode: "tl"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: -width / 2
                y: -height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew
            }
            CropHandle {
                objectName: "imageCropHandle-tr-" + viewport.slot
                handleMode: "tr"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: parent.width - width / 2
                y: -height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew
            }
            CropHandle {
                objectName: "imageCropHandle-bl-" + viewport.slot
                handleMode: "bl"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: -width / 2
                y: parent.height - height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew
            }
            CropHandle {
                objectName: "imageCropHandle-br-" + viewport.slot
                handleMode: "br"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: parent.width - width / 2
                y: parent.height - height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew
            }
            CropHandle {
                objectName: "imageCropHandle-t-" + viewport.slot
                handleMode: "t"
                targetViewport: viewport
                overlayParent: cropOverlay
                anchors.horizontalCenter: parent.horizontalCenter
                y: -height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew && parent.width > 44
            }
            CropHandle {
                objectName: "imageCropHandle-b-" + viewport.slot
                handleMode: "b"
                targetViewport: viewport
                overlayParent: cropOverlay
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height - height / 2
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew && parent.width > 44
            }
            CropHandle {
                objectName: "imageCropHandle-l-" + viewport.slot
                handleMode: "l"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: -width / 2
                anchors.verticalCenter: parent.verticalCenter
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew && parent.height > 44
            }
            CropHandle {
                objectName: "imageCropHandle-r-" + viewport.slot
                handleMode: "r"
                targetViewport: viewport
                overlayParent: cropOverlay
                x: parent.width - width / 2
                anchors.verticalCenter: parent.verticalCenter
                visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew && parent.height > 44
            }
        }

        // Master Crop Interaction Area: non-moving viewport-level pointer capture
        // completely eliminates recursive feedback and jitter.
        MouseArea {
            id: cropInteractionArea
            objectName: "cropInteractionArea-" + viewport.slot
            anchors.fill: parent
            z: 35
            enabled: cropOverlay.visible && (cropOverlay.hasSelection || viewport.cropActive)
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton

            property string currentMode: ""
            property point dragStartPoint: Qt.point(0, 0)
            property var initialBox: null

            function hitTest(mx, my) {
                if (!cropOverlay.hasSelection)
                    return "new";
                const bx = cropOverlay.boxLeft;
                const by = cropOverlay.boxTop;
                const bw = cropOverlay.boxWidth;
                const bh = cropOverlay.boxHeight;
                const brx = bx + bw;
                const bby = by + bh;
                const tol = 16;

                // 4 corners
                if (Math.hypot(mx - bx, my - by) <= tol)
                    return "tl";
                if (Math.hypot(mx - brx, my - by) <= tol)
                    return "tr";
                if (Math.hypot(mx - bx, my - bby) <= tol)
                    return "bl";
                if (Math.hypot(mx - brx, my - bby) <= tol)
                    return "br";

                // 4 edges
                if (Math.abs(my - by) <= 8 && mx >= bx - 4 && mx <= brx + 4)
                    return "t";
                if (Math.abs(my - bby) <= 8 && mx >= bx - 4 && mx <= brx + 4)
                    return "b";
                if (Math.abs(mx - bx) <= 8 && my >= by - 4 && my <= bby + 4)
                    return "l";
                if (Math.abs(mx - brx) <= 8 && my >= by - 4 && my <= bby + 4)
                    return "r";

                // Inside box
                if (mx >= bx && mx <= brx && my >= by && my <= bby)
                    return "move";

                return "new";
            }

            cursorShape: {
                if (pressed) {
                    if (currentMode === "move")
                        return Qt.ClosedHandCursor;
                    if (currentMode === "pan")
                        return Qt.ClosedHandCursor;
                }
                const mode = pressed ? currentMode : hitTest(mouseX, mouseY);
                switch (mode) {
                case "tl":
                case "br":
                    return Qt.SizeFDiagCursor;
                case "tr":
                case "bl":
                    return Qt.SizeBDiagCursor;
                case "t":
                case "b":
                    return Qt.SizeVerCursor;
                case "l":
                case "r":
                    return Qt.SizeHorCursor;
                case "move":
                    return Qt.SizeAllCursor;
                default:
                    return Qt.CrossCursor;
                }
            }

            onPressed: mouse => {
                if (mouse.button === Qt.RightButton) {
                    currentMode = "pan";
                    viewport.dragStart = Qt.point(mouse.x, mouse.y);
                    viewport.pressStart = Qt.point(mouse.x, mouse.y);
                    viewport.dragActive = false;
                    return;
                }
                const mode = hitTest(mouse.x, mouse.y);
                currentMode = mode;
                dragStartPoint = Qt.point(mouse.x, mouse.y);
                if (mode !== "new" && cropOverlay.hasSelection) {
                    initialBox = {
                        "x": Number(viewport.workspace.cropSelection.x),
                        "y": Number(viewport.workspace.cropSelection.y),
                        "width": Number(viewport.workspace.cropSelection.width),
                        "height": Number(viewport.workspace.cropSelection.height)
                    };
                } else {
                    initialBox = null;
                    viewport.pressStart = Qt.point(mouse.x, mouse.y);
                }
            }

            onPositionChanged: mouse => {
                if (pressed) {
                    if (currentMode === "pan") {
                        const baseW = Math.max(1, previewImage.drawWidth / Math.max(0.001, viewport.workspace.zoom));
                        const baseH = Math.max(1, previewImage.drawHeight / Math.max(0.001, viewport.workspace.zoom));
                        const dx = (mouse.x - viewport.dragStart.x) / baseW;
                        const dy = (mouse.y - viewport.dragStart.y) / baseH;
                        viewport.workspace.imageReview.panBy(dx, dy);
                        viewport.dragStart = Qt.point(mouse.x, mouse.y);
                        return;
                    }

                    if (currentMode === "new") {
                        if (!viewport.cropActive && Math.hypot(mouse.x - dragStartPoint.x, mouse.y - dragStartPoint.y) >= 6) {
                            viewport.cropActive = true;
                            viewport.cropStart = dragStartPoint;
                        }
                        if (viewport.cropActive) {
                            viewport.cropCurrent = Qt.point(mouse.x, mouse.y);
                            viewport.workspace.updateCropSelection(viewport);
                        }
                        return;
                    }

                    if (!initialBox || !viewport.workspace.imageEdit)
                        return;

                    const scale = cropOverlay.imgScale;
                    if (!(scale > 0))
                        return;

                    const deltaX = Math.round((mouse.x - dragStartPoint.x) / scale);
                    const deltaY = Math.round((mouse.y - dragStartPoint.y) / scale);
                    const imgW = Number(viewport.workspace.imageEdit.imageWidth);
                    const imgH = Number(viewport.workspace.imageEdit.imageHeight);

                    if (currentMode === "move") {
                        const newX = Math.max(0, Math.min(imgW - initialBox.width, initialBox.x + deltaX));
                        const newY = Math.max(0, Math.min(imgH - initialBox.height, initialBox.y + deltaY));
                        viewport.workspace.cropSelection = {
                            "x": newX,
                            "y": newY,
                            "width": initialBox.width,
                            "height": initialBox.height,
                            "fromX": newX,
                            "fromY": newY,
                            "toX": newX + initialBox.width,
                            "toY": newY + initialBox.height
                        };
                        return;
                    }

                    let x0 = initialBox.x;
                    let y0 = initialBox.y;
                    let x1 = initialBox.x + initialBox.width;
                    let y1 = initialBox.y + initialBox.height;

                    if (currentMode.indexOf("l") !== -1)
                        x0 = Math.max(0, Math.min(initialBox.x + initialBox.width - 2, initialBox.x + deltaX));
                    if (currentMode.indexOf("r") !== -1)
                        x1 = Math.min(imgW, Math.max(initialBox.x + 2, initialBox.x + initialBox.width + deltaX));
                    if (currentMode.indexOf("t") !== -1)
                        y0 = Math.max(0, Math.min(initialBox.y + initialBox.height - 2, initialBox.y + deltaY));
                    if (currentMode.indexOf("b") !== -1)
                        y1 = Math.min(imgH, Math.max(initialBox.y + 2, initialBox.y + initialBox.height + deltaY));

                    // Ratio-locked handles follow the dragged edge pair (see the shared
                    // helper); a free ratio keeps the previous clamp-only behaviour.
                    const ratioShaped = viewport.workspace.cropSelectionWithRatio(x0, y0, Math.max(2, x1 - x0), Math.max(2, y1 - y0), currentMode.indexOf("l") !== -1 || currentMode.indexOf("r") !== -1 || Math.abs(x1 - x0) >= Math.abs(y1 - y0));
                    viewport.workspace.cropSelection = {
                        "x": ratioShaped.x,
                        "y": ratioShaped.y,
                        "width": ratioShaped.width,
                        "height": ratioShaped.height,
                        "fromX": ratioShaped.x,
                        "fromY": ratioShaped.y,
                        "toX": ratioShaped.x + ratioShaped.width,
                        "toY": ratioShaped.y + ratioShaped.height
                    };
                }
            }

            onReleased: {
                currentMode = "";
                initialBox = null;
                viewport.cropActive = false;
            }

            onCanceled: {
                currentMode = "";
                initialBox = null;
                viewport.cropActive = false;
            }

            onDoubleClicked: mouse => {
                if (hitTest(mouse.x, mouse.y) === "move") {
                    viewport.workspace.applyCropSelection();
                }
            }
        }

        // Floating Mini Action Bar
        Rectangle {
            id: cropActionBar
            objectName: "imageCropActionBar-" + viewport.slot
            visible: cropOverlay.hasSelection && !cropOverlay.isDraggingNew && cropBoxItem.visible
            z: 40
            // The bar's inner controls carry the 32 px hit-area minimum; the plate
            // keeps a 2 px breathing margin above and below them.
            implicitHeight: 36
            implicitWidth: cropActionRow.implicitWidth + 16
            radius: Theme.radiusMedium
            color: Theme.raisedPanel
            border.width: 1
            border.color: Theme.controlBorder

            x: Math.max(8, Math.min(viewport.width - width - 8, cropBoxItem.x + cropBoxItem.width - width))
            // Prefer the space below the box, fall back to the box's bottom edge,
            // then clamp inside the viewport AND above the bottom-left view-command
            // HUD. The bar and the HUD float on the canvas floor in the same
            // vertical frame, and an overlap puts the HUD's buttons (a later stage
            // sibling with higher z) on top of the bar's left chips, where clicks
            // can never reach them; a zoomed or panned crop can additionally put
            // the box itself beyond the visible canvas, so an unclamped fallback
            // would strand the bar outside the clipped viewport entirely.
            y: {
                const belowY = cropBoxItem.y + cropBoxItem.height + 8;
                const aboveY = cropBoxItem.y + cropBoxItem.height - height - 8;
                const preferredY = (belowY + height <= viewport.height - 8) ? belowY : aboveY;
                const floorY = viewport.height - height - 8;
                const maxY = viewport.commandHud.visible ? Math.min(floorY, viewport.commandHud.y - height - 8) : floorY;
                return Math.max(8, Math.min(maxY, preferredY));
            }

            Row {
                id: cropActionRow
                anchors.centerIn: parent
                spacing: Theme.spaceMain

                Text {
                    id: cropSizeLabel
                    objectName: "imageCropDimensionText-" + viewport.slot
                    text: viewport.workspace.cropSelection ? qsTr("%1 × %2 px").arg(viewport.workspace.cropSelection.width).arg(viewport.workspace.cropSelection.height) : ""
                    color: Theme.secondaryText
                    font.pixelSize: Theme.fontCaption
                    font.family: Theme.fontFamilyMono
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }

                Rectangle {
                    width: 1
                    height: 14
                    color: Theme.border
                    anchors.verticalCenter: parent.verticalCenter
                }

                // Aspect chips: picking a ratio reshapes the current selection in place
                // and constrains handle drags; 自由 releases the lock.
                ReviewActionButton {
                    objectName: "imageCropRatioFree"
                    visible: viewport.workspace.editTool === "crop"
                    checkable: true
                    checked: !(viewport.workspace.cropRatioLock > 0)
                    mirrorsState: true
                    implicitHeight: Theme.hitAreaMinimum
                    leftPadding: 8
                    rightPadding: 8
                    text: qsTr("自由")
                    onClicked: viewport.workspace.cropRatioLock = 0
                }
                ReviewActionButton {
                    objectName: "imageCropRatioOneOne"
                    visible: viewport.workspace.editTool === "crop"
                    checkable: true
                    checked: viewport.workspace.cropRatioLock > 0 && Math.abs(viewport.workspace.cropRatioLock - 1) < 0.0001
                    mirrorsState: true
                    implicitHeight: Theme.hitAreaMinimum
                    leftPadding: 8
                    rightPadding: 8
                    text: qsTr("1:1")
                    onClicked: {
                        viewport.workspace.cropRatioLock = 1;
                        viewport.workspace.applyCropRatioToSelection();
                    }
                }
                ReviewActionButton {
                    objectName: "imageCropRatioSixteenNine"
                    visible: viewport.workspace.editTool === "crop"
                    checkable: true
                    checked: viewport.workspace.cropRatioLock > 0 && Math.abs(viewport.workspace.cropRatioLock - 16 / 9) < 0.0001
                    mirrorsState: true
                    implicitHeight: Theme.hitAreaMinimum
                    leftPadding: 8
                    rightPadding: 8
                    text: qsTr("16:9")
                    onClicked: {
                        viewport.workspace.cropRatioLock = 16 / 9;
                        viewport.workspace.applyCropRatioToSelection();
                    }
                }
                ReviewActionButton {
                    objectName: "imageCropRatioFourThree"
                    visible: viewport.workspace.editTool === "crop"
                    checkable: true
                    checked: viewport.workspace.cropRatioLock > 0 && Math.abs(viewport.workspace.cropRatioLock - 4 / 3) < 0.0001
                    mirrorsState: true
                    implicitHeight: Theme.hitAreaMinimum
                    leftPadding: 8
                    rightPadding: 8
                    text: qsTr("4:3")
                    onClicked: {
                        viewport.workspace.cropRatioLock = 4 / 3;
                        viewport.workspace.applyCropRatioToSelection();
                    }
                }

                // Direct size entry: the edited side leads, the ratio pushes the other
                // side, and both clamp inside the image bounds.
                Text {
                    visible: viewport.workspace.editTool === "crop"
                    text: qsTr("宽")
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                    anchors.verticalCenter: parent.verticalCenter
                }
                TextField {
                    id: cropWidthField

                    objectName: "imageCropWidthField"
                    visible: viewport.workspace.editTool === "crop"
                    width: 54
                    height: 24
                    font.pixelSize: Theme.fontCaption
                    horizontalAlignment: TextInput.AlignHCenter
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator {
                        bottom: 1
                        top: viewport.workspace.imageEdit ? viewport.workspace.imageEdit.imageWidth : 1
                    }
                    text: viewport.workspace.cropSelection ? viewport.workspace.cropSelection.width : ""
                    onEditingFinished: {
                        viewport.workspace.applyCropSizeFromField("width", text);
                        text = Qt.binding(() => viewport.workspace.cropSelection ? viewport.workspace.cropSelection.width : "");
                    }
                    anchors.verticalCenter: parent.verticalCenter

                    background: Rectangle {
                        radius: Theme.radiusMicro
                        color: Theme.control
                        // DS-01: the U12 keyboard-only ring through the shared predicate.
                        border.width: FocusRing.keyboardFocusRing(cropWidthField) ? 2 : 1
                        border.color: FocusRing.keyboardFocusRing(cropWidthField) ? Theme.focus : Theme.controlBorder
                    }
                }
                Text {
                    visible: viewport.workspace.editTool === "crop"
                    text: "×"
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                    anchors.verticalCenter: parent.verticalCenter
                }
                TextField {
                    id: cropHeightField

                    objectName: "imageCropHeightField"
                    visible: viewport.workspace.editTool === "crop"
                    width: 54
                    height: 24
                    font.pixelSize: Theme.fontCaption
                    horizontalAlignment: TextInput.AlignHCenter
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator {
                        bottom: 1
                        top: viewport.workspace.imageEdit ? viewport.workspace.imageEdit.imageHeight : 1
                    }
                    text: viewport.workspace.cropSelection ? viewport.workspace.cropSelection.height : ""
                    onEditingFinished: {
                        viewport.workspace.applyCropSizeFromField("height", text);
                        text = Qt.binding(() => viewport.workspace.cropSelection ? viewport.workspace.cropSelection.height : "");
                    }
                    anchors.verticalCenter: parent.verticalCenter

                    background: Rectangle {
                        radius: Theme.radiusMicro
                        color: Theme.control
                        // DS-01: same U12 keyboard-only ring as the width field beside it.
                        border.width: FocusRing.keyboardFocusRing(cropHeightField) ? 2 : 1
                        border.color: FocusRing.keyboardFocusRing(cropHeightField) ? Theme.focus : Theme.controlBorder
                    }
                }

                Rectangle {
                    width: 1
                    height: 14
                    color: Theme.border
                    anchors.verticalCenter: parent.verticalCenter
                }

                // IMG-P2-d: the crop Apply/Cancel plates were pointer-only - the pointer
                // and the global Enter/Esc reached them, but a Tab user could not and a
                // screen reader got no role or name. Each now declares the same contract as
                // TransportBar's RangeChip: its own tab stop, role/name/activation keys,
                // and the 2 px Theme.focus ring. The hover MouseArea never takes focus, so
                // `activeFocus` can only arrive through Tab (FocusRing.js rule) and a
                // pointer click cannot leave a stale ring behind.
                Rectangle {
                    id: cancelBtn
                    objectName: "imageCropCancelButton-" + viewport.slot
                    signal clicked

                    activeFocusOnTab: true
                    Accessible.focusable: true
                    Accessible.role: Accessible.Button
                    // The drawn label is the name, so the two cannot drift apart.
                    Accessible.name: cancelText.text
                    Accessible.onPressAction: cancelBtn.clicked()

                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            event.accepted = true;
                            cancelBtn.clicked();
                        }
                    }
                    onClicked: {
                        viewport.workspace.cropSelection = null;
                        viewport.workspace.forceActiveFocus();
                    }
                    // The pair shares one horizontal inset; the two plates differ only by label.
                    implicitWidth: cancelText.implicitWidth + Theme.spaceSection
                    implicitHeight: Theme.hitAreaMinimum
                    radius: Theme.radiusSmall
                    color: cancelMouse.pressed ? Theme.fluentPressed : (cancelMouse.containsMouse ? Theme.fluentHover : "transparent")
                    border.color: cancelMouse.containsMouse ? Theme.borderHover : Theme.border
                    border.width: 1
                    anchors.verticalCenter: parent.verticalCenter

                    Text {
                        id: cancelText
                        anchors.centerIn: parent
                        text: qsTr("取消")
                        color: cancelMouse.containsMouse ? Theme.primaryText : Theme.secondaryText
                        font.pixelSize: Theme.fontCaption
                    }
                    MouseArea {
                        id: cancelMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: cancelBtn.clicked()
                    }
                    // 2 px keyboard ring, same rule as ReviewActionButton/RangeChip.
                    Rectangle {
                        objectName: "imageCropCancelFocusRing-" + viewport.slot
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: cancelBtn.radius + 2
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.focus
                        visible: cancelBtn.activeFocus
                    }
                }

                Rectangle {
                    id: applyBtn
                    objectName: "imageCropApplyButton-" + viewport.slot
                    signal clicked

                    activeFocusOnTab: true
                    Accessible.focusable: true
                    Accessible.role: Accessible.Button
                    // The label already names the armed tool (crop/mosaic/smart select),
                    // so the accessible name follows it instead of a second copy.
                    Accessible.name: applyText.text
                    Accessible.onPressAction: applyBtn.clicked()

                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            event.accepted = true;
                            applyBtn.clicked();
                        }
                    }
                    onClicked: {
                        viewport.workspace.applyCropSelection();
                        viewport.workspace.forceActiveFocus();
                    }
                    implicitWidth: applyText.implicitWidth + Theme.spaceSection
                    implicitHeight: Theme.hitAreaMinimum
                    radius: Theme.radiusSmall
                    color: applyMouse.pressed ? Theme.accentPressed : (applyMouse.containsMouse ? Theme.accentHover : Theme.accentFill)
                    border.color: Theme.accent
                    border.width: 1
                    anchors.verticalCenter: parent.verticalCenter

                    Text {
                        id: applyText
                        anchors.centerIn: parent
                        text: viewport.workspace.editTool === "mosaic" ? qsTr("应用马赛克") : (viewport.workspace.editTool === "smart_select" ? qsTr("智能抠出目标") : qsTr("应用裁剪"))
                        color: Theme.inverseText
                        font.pixelSize: Theme.fontCaption
                        font.weight: Font.DemiBold
                    }
                    MouseArea {
                        id: applyMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: applyBtn.clicked()
                    }
                    // 2 px keyboard ring, same rule as ReviewActionButton/RangeChip.
                    Rectangle {
                        objectName: "imageCropApplyFocusRing-" + viewport.slot
                        anchors.fill: parent
                        anchors.margins: -2
                        radius: applyBtn.radius + 2
                        color: "transparent"
                        border.width: 2
                        border.color: Theme.focus
                        visible: applyBtn.activeFocus
                    }
                }
            }
        }
    }

    MouseArea {
        id: viewportMouseArea
        objectName: "imageCanvasMouseArea-" + viewport.slot
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.MiddleButton | Qt.RightButton
        cursorShape: {
            if (viewport.dragActive)
                return Qt.ClosedHandCursor;
            if (viewport.workspace.editModeActive) {
                // IMG-P2-e: the canvas says what the armed tool will do to the pixel under
                // the pointer - aiming tools take the crosshair, the text tool the I-beam,
                // and the selection tools keep the neutral arrow.
                if (viewport.workspace.editTool === "text")
                    return Qt.IBeamCursor;
                if (viewport.workspace.editTool === "arrow" || viewport.workspace.editTool === "select")
                    return Qt.ArrowCursor;
                return Qt.CrossCursor;
            }
            // A magnified picture can be dragged to pan; the open hand says so before the
            // grab, and dragActive swaps it for the closed one.
            if (viewport.workspace.imageMagnified)
                return Qt.OpenHandCursor;
            return Qt.ArrowCursor;
        }
        onClicked: mouse => {
            if (viewport.suppressClickAfterMarquee) {
                viewport.suppressClickAfterMarquee = false;
                return;
            }
            if (mouse.button === Qt.LeftButton && !viewport.workspace.editModeActive && viewport.workspace.compareMode === 0 && viewport.workspace.hasPair && !viewport.dragActive && !viewport.marqueeActive)
                viewport.workspace.toggleSinglePairSource();
        }
        onPositionChanged: mouse => {
            if (viewport.workspace.editModeActive && viewport.workspace.imageEdit && viewport.workspace.imageEdit.strokeActive) {
                viewport.workspace.continueBrushStroke(viewport, mouse.x, mouse.y);
            } else if (viewport.annotationDragActive) {
                viewport.workspace.continueAnnotationDrag(viewport, mouse.x, mouse.y);
            } else if (viewport.cropActive) {
                viewport.cropCurrent = Qt.point(mouse.x, mouse.y);
                viewport.workspace.updateCropSelection(viewport);
            } else if (viewport.marqueeActive) {
                viewport.marqueeCurrent = Qt.point(mouse.x, mouse.y);
            } else if (pressed && viewport.workspace.imageReview) {
                const isPanButton = (mouse.buttons & Qt.RightButton) || (mouse.buttons & Qt.MiddleButton) || (!viewport.workspace.editModeActive && (mouse.buttons & Qt.LeftButton));
                if (isPanButton) {
                    if (!viewport.dragActive && Math.hypot(mouse.x - viewport.pressStart.x, mouse.y - viewport.pressStart.y) >= 3)
                        viewport.dragActive = true;
                    if (viewport.dragActive) {
                        // 1:1 exact pixel pan tracking: mouse delta maps directly to image screen delta
                        const baseW = Math.max(1, previewImage.drawWidth / Math.max(0.001, viewport.workspace.zoom));
                        const baseH = Math.max(1, previewImage.drawHeight / Math.max(0.001, viewport.workspace.zoom));
                        const dx = (mouse.x - viewport.dragStart.x) / baseW;
                        const dy = (mouse.y - viewport.dragStart.y) / baseH;
                        viewport.workspace.imageReview.panBy(dx, dy);
                        viewport.dragStart = Qt.point(mouse.x, mouse.y);
                    }
                } else if (viewport.workspace.editModeActive && (mouse.buttons & Qt.LeftButton) && !(mouse.modifiers & Qt.ShiftModifier) && !viewport.cropActive && (viewport.workspace.editTool === "crop" || viewport.workspace.editTool === "mosaic" || viewport.workspace.editTool === "smart_select")) {
                    // Start a new crop rectangle only after dragging past 6 pixels, avoiding accidental destruction of an existing selection
                    if (Math.hypot(mouse.x - viewport.pressStart.x, mouse.y - viewport.pressStart.y) >= 6) {
                        viewport.cropActive = true;
                        viewport.cropStart = viewport.pressStart;
                        viewport.cropCurrent = Qt.point(mouse.x, mouse.y);
                        viewport.workspace.updateCropSelection(viewport);
                    }
                }
            }
            viewport.workspace.applyHover(viewport, mouse.x, mouse.y, viewport.slot);
        }
        onExited: {
            viewport.workspace.clearImageHover();
        }
        onCanceled: viewport.dragActive = false
        onPressed: mouse => {
            viewport.workspace.applyHover(viewport, mouse.x, mouse.y, viewport.slot);
            // RightButton or MiddleButton always pans the canvas, both in review and edit mode
            if (mouse.button === Qt.RightButton || mouse.button === Qt.MiddleButton) {
                viewport.cropActive = false;
                viewport.marqueeActive = false;
                viewport.annotationDragActive = false;
                viewport.dragStart = Qt.point(mouse.x, mouse.y);
                viewport.pressStart = Qt.point(mouse.x, mouse.y);
                viewport.dragActive = false;
                viewport.workspace.forceActiveFocus();
                return;
            }

            // Edit mode: the left button runs the active tool (brush paints, select
            // drags an annotation, text places on click, crop/rect selects a rect).
            if (viewport.workspace.editModeActive && mouse.button === Qt.LeftButton && !(mouse.modifiers & Qt.ShiftModifier)) {
                viewport.marqueeActive = false;
                viewport.dragActive = false;
                viewport.cropActive = false;
                viewport.annotationDragActive = false;
                viewport.pressStart = Qt.point(mouse.x, mouse.y);
                if (viewport.workspace.editTool === "brush") {
                    viewport.workspace.beginBrushStroke(viewport, mouse.x, mouse.y);
                } else if (viewport.workspace.editTool === "select") {
                    viewport.annotationDragActive = viewport.workspace.beginAnnotationDrag(viewport, mouse.x, mouse.y);
                } else if (viewport.workspace.editTool === "text") {
                    // Placed on release, so a press that turns into a drag is ignored.
                } else {
                    // If no crop selection exists yet, start dragging immediately.
                    // If a crop selection already exists, wait for drag threshold in onPositionChanged
                    // so an accidental click doesn't instantly wipe the established crop selection!
                    if (!viewport.workspace.cropSelection) {
                        viewport.cropActive = true;
                        viewport.cropStart = Qt.point(mouse.x, mouse.y);
                        viewport.cropCurrent = Qt.point(mouse.x, mouse.y);
                    }
                }
            } else if (mouse.button === Qt.LeftButton && (mouse.modifiers & Qt.ShiftModifier)) {
                viewport.cropActive = false;
                viewport.annotationDragActive = false;
                viewport.marqueeActive = true;
                viewport.marqueeStart = Qt.point(mouse.x, mouse.y);
                viewport.marqueeCurrent = Qt.point(mouse.x, mouse.y);
                viewport.dragActive = false;
            } else {
                viewport.cropActive = false;
                viewport.marqueeActive = false;
                viewport.dragStart = Qt.point(mouse.x, mouse.y);
                viewport.pressStart = Qt.point(mouse.x, mouse.y);
                viewport.dragActive = false;
            }
            viewport.workspace.forceActiveFocus();
        }
        onReleased: mouse => {
            // Every release ends the pan grab: a left-drag past the 3px threshold must
            // clear dragActive too, or the closed-hand cursor and the onClicked drag gate
            // stay stuck for the next click. That release is still a drag, not a click, so
            // suppress it from toggling the source - the same suppression the annotation,
            // crop and marquee gestures already use.
            if (mouse.button === Qt.LeftButton && viewport.dragActive)
                viewport.suppressClickAfterMarquee = true;
            const probeTap = mouse.button === Qt.RightButton && !viewport.dragActive && Math.hypot(mouse.x - viewport.pressStart.x, mouse.y - viewport.pressStart.y) < 3;
            viewport.dragActive = false;
            if (mouse.button === Qt.RightButton || mouse.button === Qt.MiddleButton) {
                if (probeTap)
                    viewport.workspace.openProbeMenuAt(viewportMouseArea, previewImage, viewport.slot, mouse.x, mouse.y);
                return;
            }
            viewport.workspace.endBrushStroke();
            if (viewport.annotationDragActive) {
                viewport.annotationDragActive = false;
                viewport.suppressClickAfterMarquee = true;
                viewport.workspace.endAnnotationDrag();
            }
            if (viewport.cropActive) {
                viewport.cropActive = false;
                viewport.suppressClickAfterMarquee = true;
                viewport.workspace.updateCropSelection(viewport);
                // Fill/clear/rect/arrow are one-shot: they commit on release. Crop and
                // mosaic keep the selection for the apply button.
                viewport.workspace.applyRectTool();
            }
            if (viewport.workspace.editModeActive && viewport.workspace.editTool === "text" && Math.hypot(mouse.x - viewport.pressStart.x, mouse.y - viewport.pressStart.y) < 5) {
                // IMG-09: a tap on an existing text annotation selects it for editing
                // instead of stacking a second label on the same spot. Only a tap on
                // empty canvas places a new one, so a label can be reworded in place.
                const textTap = viewport.workspace.mapToImage(viewport, mouse.x, mouse.y);
                const selectedText = textTap && viewport.workspace.imageEdit.selectAnnotationAt(Math.round(textTap.x), Math.round(textTap.y)) ? viewport.workspace.imageEdit.annotationTextAt(viewport.workspace.imageEdit.selectedAnnotation) : "";
                if (selectedText.length > 0) {
                    viewport.workspace.annotationText = selectedText;
                } else {
                    viewport.workspace.placeTextAt(viewport, mouse.x, mouse.y);
                }
            }
            if (viewport.marqueeActive) {
                viewport.marqueeActive = false;
                viewport.suppressClickAfterMarquee = true;
                const left = Math.min(viewport.marqueeStart.x, viewport.marqueeCurrent.x);
                const right = Math.max(viewport.marqueeStart.x, viewport.marqueeCurrent.x);
                const top = Math.min(viewport.marqueeStart.y, viewport.marqueeCurrent.y);
                const bottom = Math.max(viewport.marqueeStart.y, viewport.marqueeCurrent.y);
                if (Math.abs(right - left) >= 8 && Math.abs(bottom - top) >= 8 && previewImage.sourceSize.width > 0 && previewImage.sourceSize.height > 0) {
                    const m0 = viewport.workspace.mapToImage(viewport, left, top);
                    const m1 = viewport.workspace.mapToImage(viewport, right, bottom);
                    // A release whose rectangle misses the picture entirely used to fall
                    // through silently; the status bar now says why nothing zoomed.
                    if (m0 && m1 && !(m0.x >= previewImage.sourceSize.width || m0.y >= previewImage.sourceSize.height || m1.x <= 0 || m1.y <= 0)) {
                        const sw = previewImage.sourceSize.width;
                        const sh = previewImage.sourceSize.height;
                        const normX0 = Math.max(0, Math.min(1, m0.x / sw));
                        const normY0 = Math.max(0, Math.min(1, m0.y / sh));
                        const normX1 = Math.max(0, Math.min(1, m1.x / sw));
                        const normY1 = Math.max(0, Math.min(1, m1.y / sh));
                        if (viewport.workspace.imageReview)
                            viewport.workspace.imageReview.zoomToRect(normX0, normY0, normX1, normY1);
                    } else {
                        viewport.workspace.showMarqueeNotice(qsTr("框选超出画面范围，未放大"));
                    }
                } else if (Math.abs(right - left) >= 8 || Math.abs(bottom - top) >= 8) {
                    viewport.workspace.showMarqueeNotice(qsTr("框选区域太小（至少 8×8 像素），未放大"));
                }
            }
        }
        onDoubleClicked: mouse => {
            // Qt sends a click before the double-click event. Keep the selected A/B
            // source unchanged when the user invokes the zoom gesture.
            if (mouse.button === Qt.RightButton)
                return;
            if (mouse.button === Qt.LeftButton && viewport.workspace.compareMode === 0 && viewport.workspace.hasPair)
                viewport.workspace.toggleSinglePairSource();
            viewport.workspace.toggleTrueSize();
        }
        onWheel: wheel => {
            if (!viewport.workspace.imageReview)
                return;
            const mapped = viewport.workspace.mapToImage(viewport, wheel.x, wheel.y);
            const ax = mapped ? Math.max(0, Math.min(1, mapped.x / Math.max(1, previewImage.sourceSize.width))) : 0.5;
            const ay = mapped ? Math.max(0, Math.min(1, mapped.y / Math.max(1, previewImage.sourceSize.height))) : 0.5;
            const steps = wheel.angleDelta.y / 120.0;
            const factor = Math.pow(1.15, steps);
            viewport.workspace.imageReview.zoomBy(factor, ax, ay);
            wheel.accepted = true;
        }
    }
}
