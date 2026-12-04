pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import "."
import "LayoutMetrics.js" as LayoutMetrics
import "FocusRing.js" as FocusRing
import Dvs.Ui 1.0

Rectangle {
    id: control

    property bool pixelGridEnabled: false
    // The enum values stay bound to the real type rather than copying numbers; the
    // generated .qmltypes makes qmllint resolve them now.
    readonly property int videoFilterAutoValue: ComparisonSurface.VideoFilterAuto
    readonly property int videoFilterSmoothValue: ComparisonSurface.VideoFilterSmooth
    readonly property int videoFilterPixelValue: ComparisonSurface.VideoFilterPixel

    Repeater {
        parent: surfaceLayer
        model: control.pixelGridEnabled ? dualVideoSurface.pixelGridPanels : []

        PixelGrid {
            required property var modelData
            objectName: "videoPixelGrid"
            x: Number(modelData.x)
            y: Number(modelData.y)
            width: Number(modelData.width)
            height: Number(modelData.height)
            originX: Number(modelData.originX)
            originY: Number(modelData.originY)
            stepX: Number(modelData.stepX)
            stepY: Number(modelData.stepY)
            requested: control.pixelGridEnabled
            nearest: dualVideoSurface.videoFilterMode === control.videoFilterPixelValue || (dualVideoSurface.videoFilterMode === control.videoFilterAutoValue && dualVideoSurface.physicalScalePercent >= dualVideoSurface.autoNearestThresholdPercent)
            z: 2
        }
    }

    required property var preferences
    required property color borderColor
    required property color accentColor
    required property color primaryTextColor
    required property color mutedTextColor
    required property bool chromeVisible
    required property int effectiveViewMode
    required property real wipePosition
    required property int selectedDifferenceExactness
    required property var selectedDifferenceEdge
    required property bool differenceThresholdEnabled
    required property int differenceThresholdCode
    required property int differenceThresholdPolicy
    // Hold-to-peek: while true the difference pass shows the session's reference (GT) source.
    required property bool differenceSuppressed
    // While true the difference canvas shows the reference (GT) source instead of the difference
    // pass. The indicator plate names what is on screen for as long as the state holds, so a
    // locked peek cannot be mistaken for the difference view after the HUD line has faded.
    // Plain properties (not required) so the viewport can be instantiated without a session.
    property bool differencePeekActive: false
    property bool differencePeekLocked: false
    property string differencePeekTargetLabel: ""
    // V02 (P05) full-canvas direct look: -1 = regular comparison view, otherwise the whole
    // canvas shows only that source slot (session slot order). Presentation state owned by the
    // shell; forwarded to the surface, which mirrors it into the renderer snapshot and the
    // panel geometry, so overlays and hit mapping follow the same single panel.
    property int canvasFocusSlot: -1
    property bool dualDifferenceMode: false
    // V04 dual-difference caliber: Main computes one legend/converted-note pair for the two
    // rendered panes (both candidate slots against the reference under one shared
    // threshold/gain/metric/colour scale). Empty text falls back to the single-pair wording.
    property string dualDifferenceLegendText: ""
    property bool dualDifferenceLegendExact: false
    property string dualDifferenceInexactDetail: ""
    required property int referenceSourceIndex
    required property int sourceCount
    required property bool wipeMode
    required property bool differenceMode
    required property bool analysisGridMode
    required property bool immersiveHudVisible
    required property string immersiveHudText
    required property bool showFramePending
    // U03: the waiting pill's wording is owned by the host so it can name the actual work
    // (an ordinary latest-frame fetch vs. preparing reverse-walk frames) without the
    // viewport learning about the jog state machine.
    property string framePendingText: qsTr("正在获取最新帧…")
    required property int currentFrame
    required property string differenceUnavailableDetail
    required property string combinedAlignmentStatus
    property var videoSessionEpoch: 0
    onVideoSessionEpochChanged: alignmentDetails?.close()
    required property bool singleMode
    required property int differenceFirstSlot
    required property int effectiveDifferenceEdge
    required property var sourceNames
    required property var sourceParentLabels
    required property var sourceFullPaths
    required property var sourceMediaInfo
    required property bool frameErrorBannerVisible
    required property string errorDetail
    required property bool overlayVisible
    required property bool hasErrors
    required property bool busy
    required property string overlayTitle
    required property string overlayDetail
    // True while the transport plays; the pixel readout re-samples on paused frame steps but
    // never per playback frame, so it cannot add readback work to the render loop.
    required property bool playbackActive
    property bool canvasToolsHidden: false
    property bool canvasMenuOpen: false
    property bool canvasToolsRevealed: false
    readonly property bool canvasToolsAvailable: visible && enabled && chromeVisible && !overlayVisible && sourceCount > 0 && !canvasToolsHidden
    readonly property bool canvasToolsVisible: canvasToolsAvailable && canvasToolsRevealed
    readonly property bool canvasToolsEngaged: canvasToolsHover.hovered || analysisChromeHover.hovered || alignmentDetails.visible || (canvasToolsRevealed && canvasMenuOpen) || [fitButton, resetButton, wipeOrientationButton, roiSelectButton, pixelScaleBadge, videoFilterBadge, pixelGridButton, detailsButton].some(button => button.activeFocus || button.pressed)

    function updateCanvasToolsReveal() {
        if (!canvasToolsAvailable) {
            canvasToolsTimer.stop();
            alignmentDetails.close();
            canvasToolsRevealed = false;
        } else if (canvasToolsEngaged) {
            canvasToolsTimer.stop();
            canvasToolsRevealed = true;
        } else if (canvasToolsRevealed) {
            canvasToolsTimer.restart();
        }
    }

    onCanvasToolsAvailableChanged: updateCanvasToolsReveal()
    onCanvasToolsEngagedChanged: updateCanvasToolsReveal()

    function focusCanvasTools() {
        if (!canvasToolsAvailable)
            return;
        canvasToolsRevealed = true;
        fitButton.forceActiveFocus(Qt.ShortcutFocusReason);
        updateCanvasToolsReveal();
    }

    Timer {
        id: canvasToolsTimer
        interval: 1200
        onTriggered: control.canvasToolsRevealed = false
    }

    property string alignmentModeName: ""
    property string inexactReason: ""

    // V01 "全景 + 局部" task preset. The shell already gates the mode by source count; the
    // local guard keeps the strip off if that ever drifts. The surface itself never renders
    // this mode - the panorama keeps one column per source (ThreeUp with three sources so the
    // third stays presented; SideBySide with two) and the renderer draws the local windows as
    // additional draws of the same presented frame set, so no extra decode path exists.
    // qmllint disable unqualified
    readonly property bool roiTripletMode: control.effectiveViewMode === ComparisonSurface.RoiTriplet && control.sourceCount >= 2
    // qmllint enable unqualified
    // V02 (P05): full-canvas focus suspends the preset - the panorama collapses to the focused
    // source, so there are no panels for the local windows to sample. The strip and
    // its outline hide, and the stage reclaims their space; the ROI itself stays on the
    // surface and survives leaving the focus.
    readonly property bool roiTripletStageActive: control.roiTripletMode && control.canvasFocusSlot < 0
    // Window zoom owned here so it survives leaving and re-entering the preset; the ROI
    // itself lives on the surface and therefore survives every mode switch. 0 = 适配ROI,
    // otherwise physical source-pixel percent.
    property int roiTripletZoomPercent: 0
    // U01: the strip's share of the workspace height. Session-scoped view preference driven
    // by the drag splitter; the clamp keeps it inside the 28-40 % band at all times.
    property real roiTripletStripShare: 0.34
    // How far the preset strip lifts the bottom chrome row so badges never cover the cells.
    readonly property real roiTripletStageInset: control.roiTripletStageActive ? roiTripletStrip.height + 8 : 0

    property bool roiSelecting: false
    // I02: visible affordance for the ROI marquee. Armed by the 框选区域 button (Alt+drag
    // keeps working without it), the cross cursor plus the checked button name the mode; a
    // plain drag then draws the comparison ROI instead of panning. Esc, toggling the button
    // off or resetting the view leaves it; while it is off, the default drag stays pan.
    property bool roiSelectMode: false
    // Shift marquee zooms to the selection (product "放大"); Alt marquee sets comparison ROI.
    property bool roiModeIsZoom: true
    property int roiPanel: -1
    property real roiStartX: 0
    property real roiStartY: 0
    property real roiCurrentX: 0
    property real roiCurrentY: 0
    property real panLastX: 0
    property real panLastY: 0
    // Right-button press origin: the viewer context menu opens on release at (nearly) the same
    // point, the Windows convention, so a right-drag never pops a menu under a held button.
    property real contextPressX: 0
    property real contextPressY: 0

    // Pixel readout (1009 plan C slice 3). The surface's render-thread probes answer
    // asynchronously against the frame set the renderer is presenting. A delivery is accepted
    // only while it still describes that frame - its own frame/session/generation identity must
    // equal the identity the surface presents right now - and only while its pixel coordinate
    // still matches what the current hover position maps to for that slot. Results from a
    // cursor that moved on, or from a frame that was seeked away, are dropped instead of shown
    // next to the wrong position; a value that survives while the frame moved on is labelled
    // frozen instead of being passed off as current.
    property bool pixelReadoutPositionValid: false
    property real sourceEpoch: -1
    readonly property bool pixelReadoutEnabled: canvasToolsAvailable
    property real pixelReadoutSourceX: 0
    property real pixelReadoutSourceY: 0
    property var pixelReadoutExpected: ({})
    property var pixelReadoutResults: ({})
    // Last position+frame this viewport actually spent a readback on, so mouse jitter over one
    // parked pixel cannot turn into a probe batch per event.
    property var pixelReadoutIssuedKey: null
    // Diagnostics counter (like the surface's droppedFrames): how many probe batches left
    // this viewport, from hover moves and paused frame steps alike.
    property int pixelReadoutBatchesIssued: 0
    property int pixelReadoutRequestId: 0

    signal wipePositionRequested(real position)
    // `interactive` separates a real canvas gesture (press, drag, wheel) from a pointer that
    // merely happens to be over the canvas. The host reveals the controls for both while the
    // chrome is visible; with the chrome hidden only the interactive case may wake them, so a
    // cursor parked on the canvas cannot undo the H the user just pressed.
    signal oscRevealRequested(bool interactive)
    signal contextMenuRequested
    signal roiRejected(string reason)
    // Mirrors the last roiRejected() argument so the C++ contract suite (which does not link
    // QtTest/QSignalSpy) can observe that a dropped marquee carried a non-empty reason.
    property string lastRoiRejectReason: ""
    property alias surface: dualVideoSurface
    property alias videoOutput: surfaceLayer
    // The comparison picture itself, without any viewport chrome. The export controller
    // captures this item and suppresses every overlapping sibling up the ancestor chain, so a
    // copied or saved comparison carries only the rendered comparison - no source labels,
    // badges, view commands, banners or floating transport. It is the surface (not the layer
    // around it) because the surface also knows where the video actually sits, which is how
    // the aspect-fit letterbox stays out of the export.
    readonly property Item comparisonPicture: dualVideoSurface
    readonly property bool roiEnabled: dualVideoSurface.roiEnabled
    // Normalized shared-ROI rect (V04 nearby-frames strip). Re-exported from the typed
    // surface so other files never touch the var-typed surface alias.
    readonly property real surfaceRoiLeft: dualVideoSurface.roiLeft
    readonly property real surfaceRoiTop: dualVideoSurface.roiTop
    readonly property real surfaceRoiRight: dualVideoSurface.roiRight
    readonly property real surfaceRoiBottom: dualVideoSurface.roiBottom
    // The var-typed `surface` alias defeats qmllint's type resolution from other files, so the
    // drop counter is re-exposed as a plain int computed here where ComparisonSurface resolves.
    readonly property real droppedFrames: dualVideoSurface.droppedFrames
    // How much of the bottom edge the floating transport covers. Main owns the transport geometry,
    // so it measures the overlap and hands the number in; the viewport only needs to know how far
    // to lift its own bottom controls. 0 when the transport is docked or hidden.
    property real bottomOverlayInset: 0
    // Status banners stack under the source label row (12 px inset + 42 px plate + 8 px gap), so a
    // centred banner never covers a panel's identity label.
    readonly property real stageBannerTop: control.chromeVisible ? 62 : 12
    // Keep the sampling tools together when the dock or the wipe action shortens their row.
    readonly property real samplingRowPreferredWidth: pixelScaleBadge.preferredWidth + videoFilterBadge.width + pixelGridButton.width + 16
    readonly property bool wrapSamplingTools: sourceCount > 0 && viewCommandRow.x + viewCommandRow.width + 8 + samplingRowPreferredWidth > width - 12
    readonly property bool tightSamplingRow: samplingRowPreferredWidth > width - 24
    readonly property real samplingGap: tightSamplingRow ? 4 : 8
    readonly property Item topActionRow: wrapSamplingTools ? pixelScaleBadge : viewCommandRow
    readonly property Item topControlRow: analysisChrome.visible && analysisChrome.y < topActionRow.y ? analysisChrome : topActionRow
    readonly property real bottomControlsInset: control.height - topControlRow.y

    function clearRoi() {
        dualVideoSurface.clearRoi();
    }

    // View commands shared by the chrome buttons and the keyboard shortcuts. The badge's
    // content/DPR/ROI/SAR-aware readout owns the native-size target; zoomAt follows its focal
    // point and clamps scale and center to the viewport bounds.
    function fitToWindow() {
        dualVideoSurface.resetViewport();
    }

    function resetView() {
        dualVideoSurface.clearRoi();
        dualVideoSurface.resetViewport();
        // I02: 重置视图 is the one-shot "back to normal navigation" verb; leaving the marquee
        // mode armed with its cross cursor would contradict the reset the user asked for.
        control.roiSelectMode = false;
    }

    function zoomViewStep(factor) {
        dualVideoSurface.zoomAt(0.5, 0.5, factor);
    }

    function zoomToNativeSize() {
        if (!pixelScaleBadge.targetReachable || pixelScaleBadge.pixelExact)
            return;
        dualVideoSurface.zoomAt(0.5, 0.5, 100 / pixelScaleBadge.effectivePercent);
    }

    function toggleNativeFit() {
        if (pixelScaleBadge.pixelExact)
            dualVideoSurface.resetViewport();
        else
            zoomToNativeSize();
    }

    function panelPoint(x, y) {
        return dualVideoSurface.mapSurfacePoint(x, y);
    }

    // Hover/drag moves extracted from the navigation MouseArea so contract tests can drive
    // the exact path (pan, marquee tracking, pixel readout) with synthetic positions.
    function handleNavigationMove(x, y) {
        const navigating = viewportNavigation.pressed || control.roiSelecting;
        if (navigating || (control.playbackActive && !control.canvasToolsHidden))
            control.oscRevealRequested(navigating);
        if (!control.pixelReadoutEnabled && !viewportNavigation.pressed && !control.roiSelecting)
            return;
        const point = control.panelPoint(x, y);
        if (control.roiSelecting) {
            control.roiCurrentX = x;
            control.roiCurrentY = y;
            return;
        }
        if (viewportNavigation.pressed && point.insideContent && point.panel === control.roiPanel) {
            dualVideoSurface.panBy(point.x - control.panLastX, point.y - control.panLastY);
            control.panLastX = point.x;
            control.panLastY = point.y;
            // The pan moved the content under the cursor; re-map before re-issuing.
            control.issuePixelReadout(control.panelPoint(x, y));
            return;
        }
        control.issuePixelReadout(point);
    }

    // Issues one probe per session source at the hovered content position. The surface stages
    // each slot independently and resolves the whole batch against one presented frame set, so
    // every readout row samples the same content point of the same frame. Playback never issues:
    // the readout is on-demand numeric review, and a moving cursor must not add readbacks to the
    // render loop while frames stream.
    function issuePixelReadout(point) {
        const sessionMatches = control.sourceEpoch < 0 || !dualVideoSurface.presentedFrameValid || control.sourceEpoch === dualVideoSurface.presentedSessionEpoch;
        if (!control.pixelReadoutEnabled || !point?.insideContent || point.sourceX === undefined || point.sourceY === undefined || !sessionMatches) {
            retirePixelReadout();
            return;
        }
        control.pixelReadoutPositionValid = true;
        control.pixelReadoutSourceX = Number(point.sourceX);
        control.pixelReadoutSourceY = Number(point.sourceY);
        control.pixelReadoutExpected = expectedPixelsForPosition(control.pixelReadoutSourceX, control.pixelReadoutSourceY);
        if (control.playbackActive) {
            return;
        }
        issueProbesForAllSlots();
    }

    function retirePixelReadout() {
        control.pixelReadoutPositionValid = false;
        cancelPixelReadout();
    }

    function cancelPixelReadout() {
        if (control.pixelReadoutIssuedKey !== null) {
            control.pixelReadoutIssuedKey = null;
            dualVideoSurface.cancelSourcePixelProbes();
        }
    }

    function issueProbesForAllSlots() {
        if (!control.pixelReadoutPositionValid || control.playbackActive)
            return;
        if (!pixelReadoutWantsFreshSample())
            return;
        control.pixelReadoutBatchesIssued += 1;
        control.pixelReadoutRequestId += 1;
        for (let slot = 0; slot < control.sourceCount; ++slot)
            dualVideoSurface.requestSourcePixelProbe(slot, control.pixelReadoutSourceX, control.pixelReadoutSourceY, control.pixelReadoutRequestId);
    }

    // The renderer resolves each slot's pixel from the same clamped normalized position and
    // that slot's own frame dimensions; recomputing it here yields the exact coordinate a
    // fresh delivery must carry to count as current.
    function expectedPixelsForPosition(nx, ny) {
        const upperLimit = 1.0 - Number.EPSILON;
        const cx = Math.min(Math.max(Number(nx), 0.0), upperLimit);
        const cy = Math.min(Math.max(Number(ny), 0.0), upperLimit);
        const expected = {};
        for (let slot = 0; slot < control.sourceCount; ++slot) {
            const info = slot < control.sourceMediaInfo.length ? control.sourceMediaInfo[slot] : null;
            if (!info)
                continue;
            expected[slot] = {
                "x": Math.floor(cx * Number(info.width)),
                "y": Math.floor(cy * Number(info.height))
            };
        }
        return expected;
    }

    // Same cursor pixel, same frame, same presented frame set: the rows already answer it. A new
    // key means the content under the cursor or the frame on screen moved, so a fresh batch is
    // worth its readback.
    function pixelReadoutWantsFreshSample() {
        const key = [JSON.stringify(control.pixelReadoutExpected), presentedIdentityKey()].join(":");
        if (control.pixelReadoutIssuedKey === key)
            return false;
        control.pixelReadoutIssuedKey = key;
        return true;
    }

    // Identity of the frame set the surface is presenting right now, or "none" while nothing has
    // been drawn. This is the frame the readout is allowed to speak for.
    function presentedIdentityKey() {
        if (!dualVideoSurface.presentedFrameValid)
            return "none";
        return dualVideoSurface.presentedFrameId + ":" + dualVideoSurface.presentedSessionEpoch + ":" + dualVideoSurface.presentedPlaybackGeneration;
    }

    // The renderer resolves a probe against the set it is presenting, so a fulfilled delivery
    // carries that set's identity, including failures. An explicitly invalid identity denotes
    // no presented frame; untagged results are rejected by the sink.
    function probeResultIdentityKey(result) {
        if (!Boolean(result.identityValid))
            return "none";
        return result.frameId + ":" + result.sessionEpoch + ":" + result.playbackGeneration;
    }

    // Slot-filtered sink for sourcePixelProbed. A fulfilled read must still describe the frame on
    // screen; a failure carries no values of its own, so it is accepted only while the screen still
    // shows the frame set the request was made against. Either way the row never mixes coordinates
    // with foreign values.
    function acceptPixelProbeResult(result) {
        if (!result || !control.pixelReadoutPositionValid || control.playbackActive)
            return;
        if (result.requestId === undefined || Number(result.requestId) !== control.pixelReadoutRequestId || result.identityValid === undefined)
            return;
        if ((result.valid && !result.identityValid) || probeResultIdentityKey(result) !== presentedIdentityKey())
            return;
        const slot = Number(result.slot);
        const expected = control.pixelReadoutExpected[slot];
        if (!expected)
            return;
        if (Boolean(result.valid)) {
            if (Number(result.x) !== expected.x || Number(result.y) !== expected.y)
                return;
        }
        const updated = Object.assign({}, control.pixelReadoutResults);
        updated[slot] = result;
        control.pixelReadoutResults = updated;
    }

    // True while the accepted sample still describes the presented frame. A value that outlived a
    // seek or a frame step is kept for reference but labelled, never presented as current.
    function probeResultIsCurrent(result) {
        const identity = probeResultIdentityKey(result);
        const expected = control.pixelReadoutExpected[Number(result.slot)];
        return !control.playbackActive && identity === presentedIdentityKey() && Boolean(expected) && Number(result.x) === expected.x && Number(result.y) === expected.y;
    }

    // The frame planes a probe reads are the normalized NV12/P010 buffers the display path uses,
    // so a source that is not already 4:2:0 was resampled on the way in. Naming that per source
    // is the difference between "the file's own code values" and "what this frame holds".
    function pixelReadoutConverted(info) {
        const format = info && info.pixelFormat !== undefined ? String(info.pixelFormat) : "";
        if (format.length === 0)
            return false;
        return !["nv12", "p010le", "yuv420p", "yuv420p10le"].includes(format);
    }

    function pixelReadoutSample(slot) {
        const result = control.pixelReadoutResults[slot];
        if (!result)
            return null;
        if (result.valid)
            return dualVideoSurface.presentedFrameValid && result.sessionEpoch === dualVideoSurface.presentedSessionEpoch ? result : null;
        // A failed read only describes its request. A later frame or pixel may be readable.
        return !control.playbackActive && result.requestId === control.pixelReadoutRequestId && probeResultIdentityKey(result) === presentedIdentityKey() ? result : null;
    }

    function pixelReadoutRowText(slot) {
        const result = control.pixelReadoutSample(slot);
        const info = slot < control.sourceMediaInfo.length ? control.sourceMediaInfo[slot] : null;
        if (!info)
            return qsTr("无元数据");
        if (!result)
            return control.playbackActive ? qsTr("播放中 · 暂停后读取") : qsTr("读取中…");
        if (!Boolean(result.valid)) {
            const reason = String(result.reason);
            if (reason === "no-frame")
                return qsTr("帧未就绪");
            if (reason === "missing-slot")
                return qsTr("该源无帧");
            if (reason === "device-busy")
                return qsTr("设备忙");
            if (reason === "readback-failed")
                return qsTr("读取失败");
            return qsTr("超出画面");
        }
        const values = qsTr("像素 %1  %2  %3").arg(control.pixelReadoutCoordText(slot)).arg(control.pixelReadoutValuesText(slot, false)).arg(control.pixelReadoutFormatText(slot));
        if (control.probeResultIsCurrent(result))
            return values;
        return qsTr("冻结于第 %1 帧 · %2").arg(Number(result.frameId) + 1).arg(values);
    }

    function pixelReadoutHasValidSample(slot) {
        return Boolean(control.pixelReadoutSample(slot)?.valid);
    }

    function pixelReadoutCoordText(slot) {
        if (!control.pixelReadoutHasValidSample(slot))
            return "";
        const result = control.pixelReadoutResults[slot];
        return "(" + Number(result.x) + ", " + Number(result.y) + ")";
    }

    function pixelReadoutValuesText(slot, showFrozen = true) {
        if (!control.pixelReadoutHasValidSample(slot))
            return "";
        const result = control.pixelReadoutResults[slot];
        const frozenPrefix = !showFrozen || control.probeResultIsCurrent(result) ? "" : qsTr("冻结于第 %1 帧 · ").arg(Number(result.frameId) + 1);
        return frozenPrefix + qsTr("Y %1  Cb %2  Cr %3").arg(Number(result.luma)).arg(Number(result.cb)).arg(Number(result.cr));
    }

    // Delta column: this source minus the session's reference source. Code values only compare
    // on one numerical scale: both sides must be current samples (same presented frame set,
    // same parked coordinate) AND share the frame bit depth and the source colour range. The
    // renderer's normalized NV12/P010 display planes say nothing about cross-depth value
    // equality - a 10-bit code next to an 8-bit code, or limited next to full, is not a delta,
    // it is two scales. Anything less shows the em dash with the reason one hover away.
    function pixelReadoutDeltaReason(slot) {
        const reference = control.referenceSourceIndex;
        if (reference < 0 || reference >= control.sourceCount)
            return qsTr("会话未识别参考（GT）源");
        if (!control.pixelReadoutHasValidSample(slot) || !control.pixelReadoutHasValidSample(reference))
            return qsTr("样本不完整（读取中/失败或不可用）");
        const mine = control.pixelReadoutResults[slot];
        const base = control.pixelReadoutResults[reference];
        if (!control.probeResultIsCurrent(mine) || !control.probeResultIsCurrent(base))
            return qsTr("样本已过期（跨帧不能相减）");
        const myDepth = Number(mine.bitDepth);
        const baseDepth = Number(base.bitDepth);
        if (!(myDepth > 0) || !(baseDepth > 0) || myDepth !== baseDepth)
            return qsTr("位深不同（%1 与 %2）").arg(myDepth > 0 ? myDepth : qsTr("未知")).arg(baseDepth > 0 ? baseDepth : qsTr("未知"));
        const myInfo = slot < control.sourceMediaInfo.length ? control.sourceMediaInfo[slot] : null;
        const baseInfo = reference < control.sourceMediaInfo.length ? control.sourceMediaInfo[reference] : null;
        const myRange = myInfo && myInfo.colorRange ? String(myInfo.colorRange) : "";
        const baseRange = baseInfo && baseInfo.colorRange ? String(baseInfo.colorRange) : "";
        if (myRange.length === 0 || baseRange.length === 0)
            return qsTr("色彩范围未知");
        if (myRange !== baseRange)
            return qsTr("色彩范围不同（%1 与 %2）").arg(myRange).arg(baseRange);
        return "";
    }

    function pixelReadoutDeltaText(slot) {
        if (control.pixelReadoutDeltaReason(slot).length > 0)
            return "—";
        const reference = control.referenceSourceIndex;
        const mine = control.pixelReadoutResults[slot];
        const base = control.pixelReadoutResults[reference];
        const signed = value => (value > 0 ? "+" : "") + Math.round(value);
        return "Δ " + signed(Number(mine.luma) - Number(base.luma)) + " " + signed(Number(mine.cb) - Number(base.cb)) + " " + signed(Number(mine.cr) - Number(base.cr));
    }

    function pixelReadoutFormatText(slot, sourceSeparator = " ") {
        if (!control.pixelReadoutHasValidSample(slot))
            return "";
        const result = control.pixelReadoutResults[slot];
        const info = slot < control.sourceMediaInfo.length ? control.sourceMediaInfo[slot] : null;
        if (!info)
            return "";
        const depth = Number(result.bitDepth) > 0 ? qsTr("%1-bit").arg(Number(result.bitDepth)) : "";
        const range = info.colorRange ? String(info.colorRange) : qsTr("范围未知");
        const converted = control.pixelReadoutConverted(info) ? qsTr("已转换") : "";
        const normalizedFormat = Number(result.bitDepth) === 10 ? "P010" : "NV12";
        const sourceFormat = info.pixelFormat ? qsTr("来源 %1").arg(String(info.pixelFormat)) : qsTr("来源格式未知");
        const plane = [normalizedFormat, depth, range].filter(part => part.length > 0).join(" ");
        return plane + sourceSeparator + [sourceFormat, converted].filter(part => part.length > 0).join(" ");
    }

    // A paused frame step keeps the parked cursor's values current; during playback the
    // readout freezes instead of adding readbacks to every presented frame.
    function refreshPixelReadoutAfterFrameChange() {
        if (control.playbackActive || !control.pixelReadoutEnabled)
            return;
        if (viewportNavigation && viewportNavigation.containsMouse)
            issuePixelReadout(control.panelPoint(viewportNavigation.mouseX, viewportNavigation.mouseY));
        else if (control.pixelReadoutPositionValid)
            issueProbesForAllSlots();
    }

    onPlaybackActiveChanged: {
        if (control.playbackActive) {
            cancelPixelReadout();
        } else {
            refreshPixelReadoutAfterFrameChange();
        }
    }
    onPixelReadoutEnabledChanged: {
        if (!pixelReadoutEnabled)
            retirePixelReadout();
        else
            Qt.callLater(control.refreshPixelReadoutAfterFrameChange);
    }
    onSourceEpochChanged: {
        pixelReadoutResults = {};
        retirePixelReadout();
        Qt.callLater(control.refreshPixelReadoutAfterFrameChange);
    }

    function sourceFilename(slot) {
        return slot >= 0 && slot < control.sourceNames.length ? String(control.sourceNames[slot]) : "";
    }

    function sourceParentLabel(slot) {
        return slot >= 0 && slot < control.sourceParentLabels.length ? String(control.sourceParentLabels[slot]) : "";
    }

    function sourceFullPath(slot) {
        return slot >= 0 && slot < control.sourceFullPaths.length ? String(control.sourceFullPaths[slot]) : "";
    }

    // T6: every applicable inexactness dimension is named side by side. The single
    // exactness enum can only report the highest-priority reason, so a pair that is
    // temporally aligned, spatially resampled and display-space converted at once
    // would otherwise hide two of the three limitations. The pixel dimension is phrased as the
    // two questions a reviewer decides between: the viewing path (what the display shows after
    // normalization) and the numeric review path (the source's own plane code values).
    function comparisonDimensionsLabel(edge) {
        if (!edge || Number(edge.dimensionsAvailable) !== 1)
            return qsTr("比较语义不可用");
        const parts = [];
        parts.push(Number(edge.temporalExact) === 1 ? qsTr("时间 索引及时间戳一致") : qsTr("时间 映射或时间戳不同"));
        parts.push(Number(edge.spatialExact) === 1 ? qsTr("空间 原尺寸") : qsTr("空间 尺寸或几何不同"));
        parts.push(Number(edge.pixelExact) === 1 ? qsTr("像素 数值审查路径（原码值）") : qsTr("像素 观看路径（已做显示转换，非原码值）"));
        return parts.join(" · ");
    }

    function comparisonFrameTimesLabel(edge) {
        if (!edge)
            return "";
        const firstFrame = Number(edge.firstSourceFrame);
        const secondFrame = Number(edge.secondSourceFrame);
        const firstId = Number(edge.firstSourceId) + 1;
        const secondId = Number(edge.secondSourceId) + 1;
        const firstText = firstFrame >= 0 ? qsTr("源 %1 第 %2 帧 / %3 ms").arg(firstId).arg(firstFrame + 1).arg((Number(edge.firstPresentationTimeUs) / 1000).toFixed(2)) : qsTr("源 %1 缺失").arg(firstId);
        const secondText = secondFrame >= 0 ? qsTr("源 %2 第 %3 帧 / %4 ms").arg(secondId).arg(secondFrame + 1).arg((Number(edge.secondPresentationTimeUs) / 1000).toFixed(2)) : qsTr("源 %1 缺失").arg(secondId);
        let text = firstText + "；" + secondText;
        if (control.inexactReason.length > 0)
            text += "\n" + qsTr("⚠️ 无法精确对应原因：%1").arg(control.inexactReason);
        return text;
    }

    function surfaceLabelGeometry(index) {
        const label = surfaceLabelRepeater.itemAt(index);
        if (!label)
            return {};
        const panel = dualVideoSurface.sourcePanelRects[index];
        return {
            "sourceSlot": Number(panel.slot),
            "x": label.x,
            "width": label.width,
            "visible": label.visible
        };
    }

    objectName: "mediaViewportFocusTarget"
    focus: true
    // I02: Esc leaves the marquee mode. The viewport is the stage's focus item, so this is the
    // receiver for an Esc no other layer owns: the presentation Esc (full screen / hidden
    // chrome) and the jog-end Esc stay enabled in exactly those states, and Qt's shortcut
    // layer runs before item key delivery, so this handler only sees the idle-chrome case.
    Keys.onEscapePressed: event => {
        if (control.roiSelectMode) {
            control.roiSelectMode = false;
            event.accepted = true;
        }
    }
    color: Theme.stageWell
    border.color: control.borderColor
    border.width: control.chromeVisible ? 1 : 0
    radius: control.chromeVisible ? 7 : 0
    clip: true
    TapHandler {
        onTapped: control.forceActiveFocus()
    }

    Item {
        id: surfaceLayer

        // Docked only while the preset is active; otherwise this reduces exactly to the old
        // anchors.fill geometry (height = parent - 2 margins), so the default view is
        // byte-identical when the preset is off.
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: control.chromeVisible ? 1 : 0
        }
        height: parent.height - 2 * (control.chromeVisible ? 1 : 0) - (control.roiTripletStageActive ? roiTripletStrip.height + 8 : 0)

        // The type is runtime-registered; startup smoke coverage verifies the registration.
        // qmllint disable import unqualified unresolved-type
        ComparisonSurface {
            id: dualVideoSurface

            // Auto sampling keys off the badge's physical percent so the readout, the 100% action
            // and the sampler can never disagree.
            physicalScalePercent: pixelScaleBadge.effectivePercent
            objectName: "dualVideoSurface"
            Accessible.name: qsTr("CompareStation 同步对比画面")
            // The preset keeps the panorama on one column per source; the renderer has no panel
            // layout for RoiTriplet and the local windows are renderer-side extra draws. ThreeUp
            // (not SideBySide) with three sources because the third column must stay presented;
            // with two sources SideBySide presents both.
            viewMode: control.roiTripletMode ? (control.sourceCount >= 3 ? ComparisonSurface.ThreeUp : ComparisonSurface.SideBySide) : control.effectiveViewMode
            differenceMetric: control.preferences ? control.preferences.differenceMetric : ComparisonSurface.RgbAbsolute
            differenceGain: control.preferences ? control.preferences.differenceGain : ComparisonSurface.Gain1x
            differenceEdge: control.effectiveDifferenceEdge
            differenceFilter: control.preferences ? control.preferences.differenceFilter : ComparisonSurface.Bilinear
            wipePosition: control.wipePosition
            exactPlaneAvailable: control.selectedDifferenceExactness === 0
            thresholdEnabled: control.differenceThresholdEnabled
            threshold: Number(control.differenceThresholdCode) / 255
            thresholdPolicy: control.differenceThresholdPolicy
            differenceSuppressed: control.differenceSuppressed
            referenceSlot: control.referenceSourceIndex >= 0 ? control.referenceSourceIndex : 0
            canvasFocusSlot: control.canvasFocusSlot
            sourceDisplayInfo: control.sourceMediaInfo
            anchors.fill: parent
            onSourcePixelProbed: result => control.acceptPixelProbeResult(result)
            onPresentedFrameIdentityChanged: control.refreshPixelReadoutAfterFrameChange()
            onDifferenceSuppressedChanged: {
                // The GT can have another aspect ratio or rotation. The parked hover belonged
                // to the previous canvas geometry; retire it until the next pointer mapping.
                control.retirePixelReadout();
            }
            onCanvasFocusSlotChanged: {
                // Same rule as the GT peek: the focused source can have another aspect ratio
                // or rotation, so the parked hover described the previous canvas geometry.
                // Retire it until the next pointer mapping; the readout then re-maps through
                // the single focus panel and cannot quote the wrong slot.
                control.retirePixelReadout();
            }
        }
        // qmllint enable import unqualified unresolved-type

        // The panorama marks the shared ROI while the preset is active ("全景标出区域").
        // Rects come from the surface, resolved with the same pure geometry the render path
        // draws, so the outline can never drift from the picture. Hidden while the canvas is
        // focused on one source - the strip is hidden then, and there is no panorama to mark.
        Repeater {
            objectName: "roiTripletOutlineRepeater"

            model: control.roiTripletMode && control.canvasFocusSlot < 0 && dualVideoSurface.roiEnabled ? dualVideoSurface.roiTripletOutlineRects : []

            delegate: Rectangle {
                id: roiOutline

                required property var modelData

                objectName: "roiTripletOutline"
                readonly property bool resolved: Boolean(roiOutline.modelData) && Number(roiOutline.modelData.width) > 1 && Number(roiOutline.modelData.height) > 1

                visible: roiOutline.resolved
                x: roiOutline.resolved ? Number(roiOutline.modelData.x) : 0
                y: roiOutline.resolved ? Number(roiOutline.modelData.y) : 0
                width: roiOutline.resolved ? Number(roiOutline.modelData.width) : 0
                height: roiOutline.resolved ? Number(roiOutline.modelData.height) : 0
                color: "transparent"
                border.color: control.accentColor
                border.width: 2
                radius: Theme.radiusNano
                z: 9
            }
        }
    }

    Repeater {
        objectName: "panelDividerRepeater"
        // Full-canvas focus collapses the layout to one panel, so there is no split to draw.
        model: control.sourceCount > 1 && control.canvasFocusSlot < 0 && !control.wipeMode && (!control.differenceMode || control.analysisGridMode || control.dualDifferenceMode) ? dualVideoSurface.sourcePanelRects : []

        Rectangle {
            required property var modelData

            x: Math.round(Number(modelData.x))
            y: Math.round(Number(modelData.y))
            width: Math.round(Number(modelData.width))
            height: Math.round(Number(modelData.height))
            color: "transparent"
            border.width: 1
            border.color: Theme.stageDivider
            z: 8
        }
    }

    // E1: expose the surface's wipe split axis and position conversions so the host can
    // route the W toggle and the Alt+Up/Down moves without touching internals.
    readonly property int wipeOrientation: dualVideoSurface.wipeOrientation
    function setWipeOrientation(orientation) {
        dualVideoSurface.wipeOrientation = orientation;
    }
    function wipePositionForLogicalY(y) {
        return dualVideoSurface.wipePositionForLogicalY(y);
    }
    function wipeSplitLogicalY() {
        // wipeSplitLogicalY on the surface is a qreal Q_PROPERTY, not a method: read it as a
        // property value here so callers of this wrapper never invoke it as a function.
        return dualVideoSurface.wipeSplitLogicalY;
    }

    WipeHandle {
        // Hidden while the canvas is focused: no wipe composite is rendered then, so a
        // draggable split would promise interaction the picture does not have.
        visible: control.wipeMode && control.canvasFocusSlot < 0
        z: 50
        surfaceItem: dualVideoSurface
        orientation: dualVideoSurface.wipeOrientation
        position: control.wipePosition
        onPositionRequested: position => control.wipePositionRequested(position)
    }

    Repeater {
        model: !control.chromeVisible && control.sourceCount > 1 ? dualVideoSurface.sourcePanelRects : []

        // Immersive letters keep each source's identity colour, like the full labels do.
        Rectangle {
            id: immersiveLetter

            required property var modelData
            readonly property int slot: Number(modelData.slot)

            x: Math.max(8, Math.min(parent.width - width - 8, Number(modelData.x) + 8))
            y: 8
            width: 30
            height: 26
            radius: Theme.radiusSmall
            color: Theme.stageLabel
            border.color: Theme.sourceBorder(immersiveLetter.slot)
            z: 10

            Text {
                anchors.centerIn: parent
                text: String.fromCharCode(65 + immersiveLetter.slot)
                color: Theme.sourceColor(immersiveLetter.slot)
                font.bold: true
                font.pixelSize: Theme.fontSecondary
            }
        }
    }

    Rectangle {
        objectName: "immersiveReviewHud"
        visible: !control.chromeVisible && control.immersiveHudVisible && control.immersiveHudText.length > 0
        opacity: visible ? 1.0 : 0.0
        z: 45
        width: Math.min(Math.max(0, parent.width - 24), immersiveHudLabel.implicitWidth + 24)
        height: Math.max(34, immersiveHudLabel.implicitHeight + 12)
        radius: Theme.radiusSubtle
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        anchors {
            bottom: parent.bottom
            bottomMargin: Math.max(18, control.bottomOverlayInset) + control.roiTripletStageInset
            horizontalCenter: parent.horizontalCenter
        }

        Motion {
            id: motion
        }

        Behavior on opacity {
            NumberAnimation {
                easing.type: motion.settle
                duration: motion.duration(Theme.animationFast)
            }
        }

        Text {
            id: immersiveHudLabel

            text: control.immersiveHudText
            width: Math.max(0, parent.width - 24)
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            color: control.primaryTextColor
            font.pixelSize: Theme.fontBody
            anchors.centerIn: parent
        }
    }

    Rectangle {
        objectName: "framePendingIndicator"
        visible: control.showFramePending && control.currentFrame >= 0
        z: 40
        radius: Theme.radiusLarge
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        width: pendingRow.implicitWidth + 22
        height: 30
        anchors {
            top: parent.top
            right: parent.right
            margins: 12
        }

        Row {
            id: pendingRow

            spacing: 7
            anchors.centerIn: parent

            BusyIndicator {
                width: 16
                height: 16
                running: parent.parent.visible
            }
            Text {
                text: control.framePendingText
                color: control.mutedTextColor
                font.pixelSize: Theme.fontSecondary
            }
        }
    }

    MouseArea {
        id: viewportNavigation

        objectName: "viewportNavigation"
        // Panorama gestures stop at the preset strip; identical to the old fill+margins
        // geometry while the preset is off.
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            bottom: control.roiTripletStageActive ? roiTripletStrip.top : parent.bottom
            margins: 1
        }
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        // I02: the cursor names the interaction before the first press - cross while the
        // marquee is armed or being drawn, grab hands while a magnified picture can be dragged
        // to pan (the same contract the image viewport draws), the standard arrow otherwise.
        cursorShape: {
            if (control.roiSelectMode || control.roiSelecting)
                return Qt.CrossCursor;
            // viewScale is fit-relative: 1.0 is exactly "fit", so only a scale above it has
            // content outside the viewport to pan.
            if (!(dualVideoSurface.viewScale > 1.0001))
                return Qt.ArrowCursor;
            return pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor;
        }

        onWheel: wheel => {
            control.oscRevealRequested(true);
            const point = control.panelPoint(wheel.x, wheel.y);
            if (!point.insideContent) {
                control.issuePixelReadout(point);
                wheel.accepted = false;
                return;
            }
            dualVideoSurface.zoomAt(point.x, point.y, wheel.angleDelta.y > 0 ? 1.25 : 0.8);
            // The zoom moved the content under the cursor; re-map before re-issuing.
            control.issuePixelReadout(control.panelPoint(wheel.x, wheel.y));
            wheel.accepted = true;
        }
        onPressed: mouse => {
            control.oscRevealRequested(true);
            if (mouse.button === Qt.RightButton) {
                control.contextPressX = mouse.x;
                control.contextPressY = mouse.y;
                return;
            }
            const point = control.panelPoint(mouse.x, mouse.y);
            if (!point.insideContent) {
                control.roiPanel = -1;
                control.forceActiveFocus();
                return;
            }
            control.roiPanel = point.panel;
            control.panLastX = point.x;
            control.panLastY = point.y;
            if ((mouse.modifiers & Qt.ShiftModifier) !== 0) {
                // Unified with the image workspace: Shift+drag zooms to the marquee.
                control.roiSelecting = true;
                control.roiModeIsZoom = true;
                control.roiStartX = mouse.x;
                control.roiStartY = mouse.y;
                control.roiCurrentX = mouse.x;
                control.roiCurrentY = mouse.y;
            } else if ((mouse.modifiers & Qt.AltModifier) !== 0) {
                control.roiSelecting = true;
                control.roiModeIsZoom = false;
                control.roiStartX = mouse.x;
                control.roiStartY = mouse.y;
                control.roiCurrentX = mouse.x;
                control.roiCurrentY = mouse.y;
            } else if (control.roiSelectMode) {
                // I02: the visible 框选区域 mode turns the plain drag into the ROI marquee,
                // so the gesture no longer depends on remembering the Alt chord.
                control.roiSelecting = true;
                control.roiModeIsZoom = false;
                control.roiStartX = mouse.x;
                control.roiStartY = mouse.y;
                control.roiCurrentX = mouse.x;
                control.roiCurrentY = mouse.y;
            }
            control.forceActiveFocus();
        }
        onPositionChanged: mouse => control.handleNavigationMove(mouse.x, mouse.y)
        onExited: control.retirePixelReadout()
        onReleased: mouse => {
            if (mouse.button === Qt.RightButton) {
                // A right-drag is not a context click: only a release within a few pixels of
                // the press opens the menu, so dragging over the picture never pops it.
                if (Math.hypot(mouse.x - control.contextPressX, mouse.y - control.contextPressY) < 4)
                    control.contextMenuRequested();
                return;
            }
            if (control.roiSelecting) {
                const start = control.panelPoint(control.roiStartX, control.roiStartY);
                const end = control.panelPoint(mouse.x, mouse.y);
                if (start.insideContent && end.insideContent && start.panel === end.panel && start.sourceX !== undefined && start.sourceY !== undefined && end.sourceX !== undefined && end.sourceY !== undefined) {
                    if (control.roiModeIsZoom)
                        dualVideoSurface.zoomToNormalizedRect(start.sourceX, start.sourceY, end.sourceX, end.sourceY);
                    else
                        dualVideoSurface.setRoiNormalized(start.sourceX, start.sourceY, end.sourceX, end.sourceY);
                } else if (!start.insideContent || !end.insideContent || start.panel !== end.panel) {
                    // Released in the letterbox or the other panel: nothing was selected, so the
                    // marquee is dropped - but never silently. roiSelectMode stays armed per its
                    // documented contract; only the silence is removed here.
                    control.lastRoiRejectReason = qsTr("框选未应用：请在画面内按住并拖动");
                    control.roiRejected(control.lastRoiRejectReason);
                } else {
                    // Inside one panel, but a corner did not map to a source pixel (empty or
                    // sub-pixel drag), so there is no rect to apply.
                    control.lastRoiRejectReason = qsTr("框选未应用：区域太小");
                    control.roiRejected(control.lastRoiRejectReason);
                }
            }
            control.roiSelecting = false;
            control.roiModeIsZoom = true;
            control.roiPanel = -1;
        }
        // Double-click unifies with the image workspace: toggle native size <-> fit. Full
        // screen stays on F11 only. An active ROI marquee keeps its own double-click verb.
        onDoubleClicked: {
            if (control.roiEnabled)
                control.clearRoi();
            else
                control.toggleNativeFit();
        }
    }

    Rectangle {
        visible: control.roiSelecting
        x: Math.min(control.roiStartX, control.roiCurrentX)
        y: Math.min(control.roiStartY, control.roiCurrentY)
        width: Math.abs(control.roiCurrentX - control.roiStartX)
        height: Math.abs(control.roiCurrentY - control.roiStartY)
        color: Theme.selectionFill
        border.color: control.accentColor
        border.width: 1
    }

    Rectangle {
        id: analysisChrome

        objectName: "analysisControlsChrome"
        readonly property bool hasDetails: control.combinedAlignmentStatus.length > 0 || alignmentDetails.visible
        visible: control.canvasToolsVisible && (hasDetails || control.differenceMode || dualVideoSurface.roiEnabled || control.alignmentModeName.length > 0 || control.differenceThresholdEnabled)
        enabled: visible
        z: 30

        readonly property real commandsRight: control.wrapSamplingTools ? viewCommandRow.x + viewCommandRow.width : pixelGridButton.x + pixelGridButton.width
        readonly property real rowSpace: control.width - 12 - commandsRight - 8
        // The details button can carry a long legend on demand. Keep it on the
        // command row whenever both its action and a short preview fit there.
        width: Math.min(hasDetails && rowSpace >= detailsButton.implicitWidth + 64 ? rowSpace : Math.max(0, parent.width - 24), analysisStatus.implicitWidth + 18 + (hasDetails ? detailsButton.implicitWidth : 0))
        readonly property bool fitsBesideCommands: x >= commandsRight + 8
        readonly property bool fitsBesideSampling: control.wrapSamplingTools && x >= pixelGridButton.x + pixelGridButton.width + 8
        height: hasDetails ? Theme.hitAreaMinimum : 28
        // On the theme scale (micro 4 / subtle 6 / small 8 / medium 10 / large 12 / card 18):
        // the floating stage plates are one tier, so a status plate and a badge share a corner.
        radius: Theme.radiusSubtle
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        anchors {
            right: parent.right
            rightMargin: 12
            bottom: fitsBesideCommands ? viewCommandRow.bottom : (fitsBesideSampling ? pixelScaleBadge.bottom : control.topActionRow.top)
            bottomMargin: fitsBesideCommands || fitsBesideSampling ? 0 : 8
        }

        HoverHandler {
            id: analysisChromeHover
        }
        ToolTip.visible: analysisChromeHover.hovered && !alignmentDetails.visible && (control.differenceMode || control.alignmentModeName.length > 0)
        ToolTip.text: (analysisStatus.truncated ? analysisStatus.text + "\n" : "") + control.comparisonFrameTimesLabel(control.selectedDifferenceEdge)

        Label {
            id: analysisStatus

            objectName: "analysisStatusText"
            text: {
                const parts = [];
                if (control.alignmentModeName.length > 0)
                    parts.push(qsTr("对齐：%1").arg(control.alignmentModeName));
                if (control.differenceMode) {
                    // Dual difference reads one combined legend for both panes; the single-pair
                    // dimension wording stays for plain difference/grid modes.
                    if (control.dualDifferenceMode && control.dualDifferenceLegendText.length > 0)
                        parts.push(control.dualDifferenceLegendText);
                    else
                        parts.push(control.comparisonDimensionsLabel(control.selectedDifferenceEdge));
                }
                if (control.differenceThresholdEnabled)
                    parts.push(qsTr("阈值已启用 (%1)").arg(control.differenceThresholdCode));
                if (dualVideoSurface.roiEnabled)
                    parts.push(qsTr("ROI 已启用"));
                return parts.join(" · ");
            }
            // Exactness describes the pixel comparison (format, colour space, geometry), so only
            // difference mode is tinted; plain side-by-side viewing stays neutral. In dual mode
            // the tint covers both rendered panes under their one shared caliber.
            color: !control.differenceMode ? Theme.secondaryText : (control.dualDifferenceMode && control.dualDifferenceLegendText.length > 0 ? (control.dualDifferenceLegendExact ? Theme.success : Theme.warning) : (control.inexactReason.length === 0 && control.selectedDifferenceExactness === 0 ? Theme.success : Theme.warning))
            font.pixelSize: Theme.fontCaption
            width: Math.max(0, parent.width - 18 - (analysisChrome.hasDetails ? detailsButton.implicitWidth : 0))
            elide: Text.ElideRight
            anchors.left: parent.left
            anchors.leftMargin: 9
            anchors.verticalCenter: parent.verticalCenter
        }

        ViewCommandButton {
            id: detailsButton

            objectName: "alignmentDetailsButton"
            visible: analysisChrome.hasDetails
            text: analysisStatus.text.length > 0 ? qsTr("详情") : qsTr("对齐详情")
            Accessible.name: qsTr("对齐与分析详情")
            helpText: qsTr("查看当前帧的完整映射和分析信息")
            implicitWidth: contentItem.implicitWidth + 16
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            onClicked: alignmentDetails.open()
        }

        Popup {
            id: alignmentDetails

            objectName: "alignmentDetailsPopup"
            property bool popupInputContext: true
            x: analysisChrome.width - width
            y: -height - 6
            width: Math.min(460, Math.max(1, control.width - 24))
            height: Math.min(240, Math.max(1, control.height - 24), alignmentDetailText.implicitHeight + 2 * padding)
            margins: 8
            padding: 12
            focus: true
            // Frame mappings change during playback. Keep the text being read or
            // selected stable until the user asks for the next report.
            onAboutToShow: {
                const heading = control.currentFrame >= 0 ? qsTr("打开时的第 %1 帧").arg(control.currentFrame + 1) : qsTr("打开时的对齐与分析");
                alignmentDetailText.text = heading + "\n" + control.combinedAlignmentStatus;
                alignmentDetailText.cursorPosition = 0;
            }
            onOpened: alignmentDetailText.forceActiveFocus()

            background: Rectangle {
                color: Theme.menu
                border.color: Theme.menuBorder
                radius: Theme.radiusSmall
            }
            contentItem: ScrollView {
                id: detailScroll

                objectName: "alignmentDetailScroll"
                clip: true
                contentWidth: availableWidth
                ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                ScrollBar.vertical: VcsScrollBar {
                    objectName: "alignmentDetailScrollBar"
                    parent: detailScroll
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    visible: alignmentDetailText.contentHeight > detailScroll.availableHeight + 0.5
                }

                TextArea {
                    id: alignmentDetailText

                    objectName: "alignmentDetailText"
                    Accessible.name: qsTr("对齐与分析详情")
                    readOnly: true
                    selectByMouse: true
                    selectByKeyboard: true
                    textFormat: TextEdit.PlainText
                    wrapMode: TextEdit.Wrap
                    color: Theme.primaryText
                    font.pixelSize: Theme.fontSecondary
                    padding: 0
                    rightPadding: 12
                    background: null
                }
            }
        }

        onEnabledChanged: {
            if (!enabled)
                alignmentDetails?.close();
        }
        onVisibleChanged: {
            if (!visible)
                alignmentDetails?.close();
        }
    }

    // Reuse the pixel-scale badge as a fixed 100% action. The adjacent readout keeps
    // the actual scale visible when aspect ratio or the surface limits prevent 1:1.
    CanvasActionButton {
        id: pixelScaleBadge

        objectName: "viewportPixelScaleBadge"
        enabled: visible && control.sourceCount > 0 && !control.overlayVisible && targetReachable
        text: targetReachable ? qsTr("设为 100%") : qsTr("100% 不可达")
        helpText: qsTr("按首个显示源围绕观察中心缩放到 100%，保留 ROI。\n小于适应窗口时显示完整 ROI 并居中；放大时中心受视口范围约束。\n非方形像素保留显示比例。\n放大上限仍为适应窗口倍率的 64 倍；缩小时每个显示轴至少占一个物理像素。\n以旁边的实际倍率为准；适应窗口请用左侧按钮。")
        Accessible.name: text
        Accessible.description: pixelScaleLabel.text + "\n" + helpText
        visible: control.canvasToolsVisible && pixelScaleBadge.effectivePercent > 0
        z: 30

        readonly property real preferredWidth: scaleActionLabel.implicitWidth + 10 + pixelScaleLabel.implicitWidth + 18
        readonly property bool stackReadout: scaleActionLabel.implicitWidth + pixelScaleContents.columnSpacing + pixelScaleLabel.implicitWidth > availableWidth
        height: Math.max(32, pixelScaleContents.implicitHeight + 4)
        width: control.tightSamplingRow ? Math.max(1, control.width - 24 - videoFilterBadge.width - pixelGridButton.width - 2 * control.samplingGap) : preferredWidth
        leftPadding: control.tightSamplingRow ? 6 : 9
        rightPadding: leftPadding
        topPadding: 0
        bottomPadding: 0
        x: control.wrapSamplingTools ? viewCommandRow.x : viewCommandRow.x + viewCommandRow.width + 8
        anchors {
            bottom: control.wrapSamplingTools ? viewCommandRow.top : viewCommandRow.bottom
            bottomMargin: control.wrapSamplingTools ? 8 : 0
        }

        readonly property var firstPanel: dualVideoSurface.sourcePanelRects.length > 0 ? dualVideoSurface.sourcePanelRects[0] : null
        readonly property int sourceSlot: firstPanel ? Number(firstPanel.slot) : -1
        readonly property var sourceExtent: {
            if (sourceSlot < 0 || sourceSlot >= control.sourceMediaInfo.length)
                return Qt.size(0, 0);
            const info = control.sourceMediaInfo[sourceSlot];
            const roiWidth = dualVideoSurface.roiEnabled ? dualVideoSurface.roiRight - dualVideoSurface.roiLeft : 1;
            const roiHeight = dualVideoSurface.roiEnabled ? dualVideoSurface.roiBottom - dualVideoSurface.roiTop : 1;
            const width = Number(info.width) * roiWidth;
            const height = Number(info.height) * roiHeight;
            if (!isFinite(width) || !isFinite(height) || width <= 0 || height <= 0)
                return Qt.size(0, 0);
            const rotation = Number(info.rotationDegrees);
            return (rotation === 90 || rotation === 270) ? Qt.size(height, width) : Qt.size(width, height);
        }
        readonly property real devicePixelRatio: Window.window ? Window.window.devicePixelRatio : 1
        readonly property real horizontalPercent: firstPanel && sourceExtent.width > 0 ? Number(firstPanel.contentWidth) / sourceExtent.width * dualVideoSurface.viewScale * devicePixelRatio * 100 : 0
        readonly property real verticalPercent: firstPanel && sourceExtent.height > 0 ? Number(firstPanel.contentHeight) / sourceExtent.height * dualVideoSurface.viewScale * devicePixelRatio * 100 : 0
        readonly property real effectivePercent: isFinite(horizontalPercent) && isFinite(verticalPercent) ? Math.min(horizontalPercent, verticalPercent) : 0
        readonly property real targetScale: effectivePercent > 0 ? dualVideoSurface.viewScale * 100 / effectivePercent : 0
        readonly property bool targetReachable: isFinite(targetScale) && targetScale > 0 && dualVideoSurface.minimumViewScale > 0 && targetScale <= 64 && dualVideoSurface.canDisplayViewScale(targetScale)
        readonly property string targetLimitText: targetScale > 64 ? qsTr("超过 64 倍上限") : qsTr("显示范围不足")
        readonly property bool uniformScale: Math.abs(horizontalPercent - verticalPercent) < 0.001
        readonly property bool pixelExact: Math.abs(horizontalPercent - 100) < 0.001 && Math.abs(verticalPercent - 100) < 0.001

        function percentText(value) {
            return value > 0 && value < 1 ? "<1" : String(Math.round(value));
        }

        contentItem: Item {
            Grid {
                id: pixelScaleContents

                anchors.verticalCenter: parent.verticalCenter
                columns: pixelScaleBadge.stackReadout ? 1 : 2
                columnSpacing: control.tightSamplingRow ? 4 : 10
                rowSpacing: 0

                Label {
                    id: scaleActionLabel

                    text: pixelScaleBadge.text
                    color: control.primaryTextColor
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                }
                Label {
                    id: pixelScaleLabel

                    objectName: "viewportPixelScaleLabel"
                    width: Math.min(implicitWidth, pixelScaleBadge.availableWidth)
                    wrapMode: Text.Wrap
                    text: {
                        const actual = pixelScaleBadge.pixelExact ? qsTr("100% 真实尺寸") : (pixelScaleBadge.uniformScale ? qsTr("画面 %1%").arg(pixelScaleBadge.percentText(pixelScaleBadge.effectivePercent)) : qsTr("横 %1% · 纵 %2%").arg(pixelScaleBadge.percentText(pixelScaleBadge.horizontalPercent)).arg(pixelScaleBadge.percentText(pixelScaleBadge.verticalPercent)));
                        return pixelScaleBadge.targetReachable ? actual : actual + " · " + pixelScaleBadge.targetLimitText;
                    }
                    color: pixelScaleBadge.pixelExact ? Theme.success : control.mutedTextColor
                    font.pixelSize: Theme.fontCaption
                }
            }
        }
        background: Rectangle {
            objectName: "pixelScaleBadgeBackground"
            radius: Theme.radiusSubtle
            color: pixelScaleBadge.hovered ? Theme.oscGlassHover : Theme.oscGlass
            // DS-01: the U12 keyboard-only ring through the shared predicate - a mouse
            // click on the badge must leave no ring behind, Tab must show one.
            border.width: FocusRing.keyboardFocusRing(pixelScaleBadge) ? 2 : 1
            border.color: FocusRing.keyboardFocusRing(pixelScaleBadge) ? Theme.focus : (pixelScaleBadge.pixelExact ? Theme.success : Theme.oscBorder)
        }
        onClicked: {
            if (!pixelScaleBadge.targetReachable)
                return;
            // The existing content/DPR/ROI/SAR-aware readout owns the target. zoomAt
            // follows its focal point and clamps both scale and center to the viewport bounds.
            const factor = 100 / pixelScaleBadge.effectivePercent;
            dualVideoSurface.zoomAt(0.5, 0.5, factor);
        }
    }

    // Sampling mode for the video slots: Auto follows the zoom (bilinear <= 200%, nearest
    // above), the explicit modes pin one behaviour. One button cycles the three modes so the
    // chrome stays compact; the label states the active mode.
    CanvasActionButton {
        id: videoFilterBadge

        objectName: "viewportVideoFilterBadge"
        enabled: visible && control.sourceCount > 0 && !control.overlayVisible
        visible: control.canvasToolsVisible
        z: 30

        height: 32
        leftPadding: 9
        rightPadding: 9
        width: Math.max(Theme.hitAreaMinimum, contentItem.implicitWidth + leftPadding + rightPadding)
        topPadding: 0
        bottomPadding: 0
        anchors {
            left: pixelScaleBadge.right
            leftMargin: control.samplingGap
            bottom: pixelScaleBadge.bottom
        }

        readonly property int mode: dualVideoSurface.videoFilterMode
        readonly property string modeText: mode === control.videoFilterPixelValue ? qsTr("像素") : (mode === control.videoFilterSmoothValue ? qsTr("平滑") : qsTr("自动"))
        text: qsTr("采样 %1").arg(modeText)
        helpText: qsTr("视频画面采样方式。\n自动：200% 以上用最近邻，保证高倍放大时像素边界可见；其余用双线性。\n平滑：始终双线性。\n像素：始终最近邻。")
        Accessible.name: text
        Accessible.description: helpText

        onClicked: {
            // Auto -> Smooth -> Pixel -> Auto.
            dualVideoSurface.videoFilterMode = (mode + 1) % 3;
        }
    }

    CanvasActionButton {
        id: pixelGridButton

        objectName: "videoPixelGridButton"
        visible: videoFilterBadge.visible
        enabled: visible
        z: 30
        anchors.left: videoFilterBadge.right
        anchors.leftMargin: control.samplingGap
        anchors.bottom: videoFilterBadge.bottom
        leftPadding: 9
        rightPadding: 9
        width: Math.max(Theme.hitAreaMinimum, contentItem.implicitWidth + leftPadding + rightPadding)
        height: Theme.hitAreaMinimum
        text: control.pixelGridEnabled ? qsTr("网格 开") : qsTr("网格 关")
        helpText: qsTr("像素网格：仅在最近邻采样且横纵实际放大均达到 800% 时显示。")
        onClicked: control.pixelGridEnabled = !control.pixelGridEnabled
    }

    // Values come from the presented NV12/P010 planes at the hovered content position.
    Rectangle {
        id: pixelReadoutPlate

        readonly property real contentWidthLimit: Math.max(1, control.width - 40)
        readonly property string sharedFormat: {
            if (control.sourceCount < 2)
                return "";
            const first = control.pixelReadoutFormatText(0);
            for (let slot = 1; slot < control.sourceCount; ++slot) {
                if (control.pixelReadoutFormatText(slot) !== first)
                    return "";
            }
            return first;
        }

        readonly property string sharedFrozenFrame: {
            if (control.sourceCount < 2)
                return "";
            const first = control.pixelReadoutSample(0);
            if (!first?.valid)
                return "";
            const identity = control.probeResultIdentityKey(first);
            for (let slot = 0; slot < control.sourceCount; ++slot) {
                const result = control.pixelReadoutSample(slot);
                if (!result?.valid || control.probeResultIdentityKey(result) !== identity || control.probeResultIsCurrent(result))
                    return "";
            }
            return qsTr("冻结于第 %1 帧").arg(Number(first.frameId) + 1);
        }

        objectName: "viewportPixelReadoutPlate"
        visible: control.pixelReadoutEnabled && control.pixelReadoutPositionValid
        clip: true
        z: 30

        radius: Theme.radiusSubtle
        color: Theme.oscGlass
        border.width: 1
        border.color: Theme.oscBorder
        width: Math.min(Math.max(0, parent.width - 24), pixelReadoutColumn.implicitWidth + 16)
        height: pixelReadoutColumn.implicitHeight + 12
        anchors {
            left: parent.left
            leftMargin: 12
            bottom: control.topControlRow.top
            // One full band above the merged single row: at fit the surface's hit/content
            // region IS the fitted extent (mapSurfacePoint returns the fit rect while
            // viewScale >= 1), so a plate hugging the row lands its centre in the bottom
            // letterbox for wide sources - and a drag starting there cannot pan (the press
            // never reaches content). The extra band restores the pre-merge clearance.
            bottomMargin: Math.max(4, Math.min(48, control.topControlRow.y - pixelReadoutPlate.height - control.stageBannerTop))
        }
        Accessible.name: qsTr("视频像素读数")
        Accessible.description: qsTr("逐源显示光标位置的 Y/Cb/Cr 码值。Δ 为该源与参考源的差值。")

        // Reserve normal code widths so digits changing under the cursor leave columns aligned.
        // Longer coordinates, frozen frame IDs and source metadata can wrap within each source.
        FontMetrics {
            id: monoMetrics

            font.family: Theme.fontFamilyMono
            font.pixelSize: Theme.fontCaption
        }
        FontMetrics {
            id: formatMetrics

            font.pixelSize: Theme.fontCaption
        }

        Column {
            id: pixelReadoutColumn

            spacing: Theme.spaceMicro
            anchors.left: parent.left
            anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter

            Row {
                spacing: 6

                Text {
                    text: qsTr("像素读数 Y/Cb/Cr")
                    color: control.mutedTextColor
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                }

                Text {
                    visible: control.referenceSourceIndex >= 0 && control.referenceSourceIndex < control.sourceCount
                    // Delta baseline naming: the column reads "this source minus X" only when
                    // the session actually identifies a reference.
                    text: qsTr("· Δ 相对 %1").arg(String.fromCharCode(65 + control.referenceSourceIndex))
                    color: Theme.accentText
                    font.pixelSize: Theme.fontCaption
                    font.weight: Font.DemiBold
                }

                HoverHandler {
                    id: pixelReadoutHeaderHover
                }

                VcsToolTip {
                    visible: pixelReadoutHeaderHover.hovered
                    text: qsTr("读数取自当前呈现帧的 NV12 或 P010 平面。若解码改变了色度格式或位深，会显示来源格式和「已转换」。\n位深取自帧格式，Limited/Full 取自来源元数据。\nΔ 为同一呈现帧、同一位置上该源减去参考源的码值。无法求差时显示 —。\n播放中保留上次读数并标出帧号，暂停后按当前光标位置重新取样。")
                }
            }

            Text {
                visible: pixelReadoutPlate.sharedFrozenFrame.length > 0
                text: pixelReadoutPlate.sharedFrozenFrame
                color: control.primaryTextColor
                font.pixelSize: Theme.fontCaption
            }

            Repeater {
                id: pixelReadoutRows

                objectName: "pixelReadoutRows"
                model: control.sourceCount

                // One aligned table row. The row container carries the legacy
                // `pixelReadoutRowText` objectName (the C++ suite's per-row handle); the
                // columns decompose the very same data the legacy string renders.
                delegate: Row {
                    id: pixelReadoutRow

                    required property int index

                    objectName: "pixelReadoutRowText"
                    readonly property bool hasValidSample: control.pixelReadoutHasValidSample(pixelReadoutRow.index)

                    spacing: Theme.spaceMain

                    Rectangle {
                        id: sourceBadge

                        width: 18
                        height: 15
                        radius: Theme.radiusTag
                        color: Theme.sourceColor(pixelReadoutRow.index)
                        border.width: 1
                        border.color: Theme.sourceBorder(pixelReadoutRow.index)

                        Text {
                            anchors.centerIn: parent
                            text: String.fromCharCode(65 + pixelReadoutRow.index)
                            color: Theme.sourceInk
                            font.bold: true
                            font.pixelSize: Theme.fontCaption
                        }
                    }
                    Flow {
                        id: fields

                        readonly property real availableWidth: Math.max(1, pixelReadoutPlate.contentWidthLimit - sourceBadge.width - pixelReadoutRow.spacing)
                        readonly property real gaps: pixelReadoutRow.hasValidSample ? (formatLabel.visible ? 3 : 2) * spacing : 0
                        readonly property real alignedDeltaWidth: Math.ceil(monoMetrics.advanceWidth("Δ +1023 +1023 +1023"))
                        readonly property bool fitsOneLine: coords.width + values.width + alignedDeltaWidth + formatLabel.width + gaps <= availableWidth
                        width: Math.min(availableWidth, coords.width + values.width + delta.width + formatLabel.width + gaps)
                        spacing: Theme.spaceMicro

                        Text {
                            id: coords

                            visible: pixelReadoutRow.hasValidSample
                            width: visible ? Math.min(fields.availableWidth, Math.ceil(Math.max(monoMetrics.advanceWidth(coords.text), monoMetrics.advanceWidth("(4095, 4095)")))) : 0
                            text: control.pixelReadoutCoordText(pixelReadoutRow.index)
                            color: control.mutedTextColor
                            font.pixelSize: Theme.fontCaption
                            font.family: Theme.fontFamilyMono
                            wrapMode: Text.Wrap
                        }
                        Text {
                            id: values

                            width: Math.min(fields.availableWidth, Math.ceil(Math.max(monoMetrics.advanceWidth(values.text), pixelReadoutRow.hasValidSample ? monoMetrics.advanceWidth(qsTr("Y 1023  Cb 1023  Cr 1023")) : 0)))
                            text: pixelReadoutRow.hasValidSample ? control.pixelReadoutValuesText(pixelReadoutRow.index, pixelReadoutPlate.sharedFrozenFrame.length === 0) : control.pixelReadoutRowText(pixelReadoutRow.index)
                            color: control.primaryTextColor
                            font.pixelSize: Theme.fontCaption
                            font.family: Theme.fontFamilyMono
                            wrapMode: Text.Wrap
                        }
                        Text {
                            id: delta

                            visible: pixelReadoutRow.hasValidSample
                            width: visible ? Math.min(fields.availableWidth, Math.max(Math.ceil(monoMetrics.advanceWidth(delta.text)), fields.fitsOneLine ? fields.alignedDeltaWidth : 0)) : 0
                            text: control.pixelReadoutDeltaText(pixelReadoutRow.index)
                            color: control.primaryTextColor
                            font.pixelSize: Theme.fontCaption
                            font.family: Theme.fontFamilyMono
                            wrapMode: Text.Wrap

                            HoverHandler {
                                id: deltaColumnHover
                            }

                            VcsToolTip {
                                visible: deltaColumnHover.hovered
                                text: {
                                    const reason = control.pixelReadoutDeltaReason(pixelReadoutRow.index);
                                    return reason.length > 0 ? qsTr("Δ 不可用：%1").arg(reason) : qsTr("Δ = 本源 − 参考源（同一呈现帧、同一坐标、位深与色彩范围一致）");
                                }
                            }
                        }
                        Text {
                            id: formatLabel

                            readonly property string unwrappedText: control.pixelReadoutFormatText(pixelReadoutRow.index)
                            visible: pixelReadoutRow.hasValidSample && pixelReadoutPlate.sharedFormat.length === 0
                            width: visible ? Math.min(fields.availableWidth, Math.ceil(formatMetrics.advanceWidth(unwrappedText))) : 0
                            text: formatMetrics.advanceWidth(unwrappedText) <= fields.availableWidth ? unwrappedText : control.pixelReadoutFormatText(pixelReadoutRow.index, "\n")
                            color: control.mutedTextColor
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.Wrap
                        }
                    }
                }
            }

            Text {
                id: sharedFormatLabel

                readonly property string unwrappedText: qsTr("各源 %1").arg(pixelReadoutPlate.sharedFormat)
                visible: pixelReadoutPlate.sharedFormat.length > 0
                width: Math.min(pixelReadoutPlate.contentWidthLimit, Math.ceil(formatMetrics.advanceWidth(unwrappedText)))
                text: formatMetrics.advanceWidth(unwrappedText) <= pixelReadoutPlate.contentWidthLimit ? unwrappedText : qsTr("各源 %1").arg(control.pixelReadoutFormatText(0, "\n"))
                color: control.mutedTextColor
                font.pixelSize: Theme.fontCaption
                wrapMode: Text.Wrap
            }
        }
    }

    // Hold-to-peek indicator: names the source the difference canvas is showing while the peek
    // holds, including when it is locked. It outlives the transient HUD line, so "I am looking
    // at the GT" stays visible for as long as it is true.
    Rectangle {
        id: differencePeekIndicator

        objectName: "differencePeekIndicator"
        visible: control.differencePeekActive && control.differenceMode
        opacity: visible ? 1 : 0
        radius: Theme.radiusSubtle
        color: Theme.oscGlass
        border.width: 1
        border.color: Theme.oscBorder
        width: Math.min(Math.max(0, parent.width - 24), peekLabel.implicitWidth + 20)
        height: 26
        z: 32
        anchors {
            left: parent.left
            leftMargin: 12
            bottom: pixelReadoutPlate.visible ? pixelReadoutPlate.top : control.topControlRow.top
            bottomMargin: 8
        }

        Behavior on opacity {
            NumberAnimation {
                easing.type: motion.settle
                duration: motion.duration(Theme.animationBase)
            }
        }

        Text {
            id: peekLabel

            anchors.centerIn: parent
            width: parent.width - 20
            elide: Text.ElideRight
            text: control.differencePeekLocked ? qsTr("已锁定直看 GT：%1").arg(control.differencePeekTargetLabel) : qsTr("直看 GT：%1").arg(control.differencePeekTargetLabel)
            color: control.primaryTextColor
            font.pixelSize: Theme.fontCaption
        }
    }

    // Fit / reset commands, same product verbs as the image workspace toolbar. One strip
    // along the canvas's lower edge (workspace redesign §8): commands, the zoom readout,
    // sampling and the grid share a baseline instead of stacking two corner rows.
    Item {
        // Passive wake area covers the command row and the space above a wrapped sampling row.
        anchors {
            left: parent.left
            right: parent.right
            bottom: viewCommandRow.bottom
            bottomMargin: -Theme.spaceMain
        }
        height: 2 * Theme.hitAreaMinimum + 2 * Theme.spaceMain
        z: 30

        HoverHandler {
            id: canvasToolsHover
            enabled: control.canvasToolsAvailable && !viewportNavigation.pressed && !control.roiSelecting
            blocking: false
        }
    }

    Row {
        id: viewCommandRow

        objectName: "viewportViewCommands"
        visible: control.canvasToolsVisible
        enabled: visible
        height: Theme.hitAreaMinimum
        z: 30

        spacing: 6
        anchors {
            left: parent.left
            leftMargin: 12
            bottom: parent.bottom
            bottomMargin: 12 + control.bottomOverlayInset + control.roiTripletStageInset
        }

        ViewCommandButton {
            id: fitButton

            objectName: "viewportFitButton"
            text: qsTr("适应窗口")
            helpText: qsTr("适应窗口并居中，保留 ROI；不改变当前帧或比较对象。")
            onClicked: control.fitToWindow()
        }
        // E1: wipe split axis toggle - a discoverable entry next to the fit/reset commands,
        // visible only in wipe mode while the full canvas is not in a direct look. The noun is
        // 分割线, the same one the mode bar, the image workspace and the shortcut table use
        // (UX-10); the qualifier names the halves (左右/上下) instead of the axis jargon.
        ViewCommandButton {
            id: wipeOrientationButton

            objectName: "viewportWipeOrientationButton"
            visible: control.wipeMode && control.canvasFocusSlot < 0
            enabled: visible && !control.overlayVisible
            text: control.wipeOrientation === 1 ? qsTr("分割线：上下") : qsTr("分割线：左右")
            helpText: control.wipeOrientation === 1 ? qsTr("当前上下切分；点击改为左右切分（W 键）。分割位置保持不变。") : qsTr("当前左右切分；点击改为上下切分（W 键）。分割位置保持不变。")
            onClicked: control.setWipeOrientation(control.wipeOrientation === 1 ? 0 : 1)
        }
        ViewCommandButton {
            id: resetButton

            objectName: "viewportResetButton"
            text: qsTr("重置视图")
            helpText: qsTr("清除 ROI，并适应窗口、居中；不改变当前帧或比较对象。")
            onClicked: control.resetView()
        }
        // I02: the visible ROI entry. Checkable with the mode bar's mirrorsState contract -
        // the checked fill names the armed state, the cross cursor repeats it on the canvas,
        // and Alt+drag keeps working without the button.
        ViewCommandButton {
            id: roiSelectButton

            objectName: "viewportRoiSelectButton"
            checkable: true
            checked: control.roiSelectMode
            mirrorsState: true
            text: control.roiSelectMode ? qsTr("框选区域 · 开") : qsTr("框选区域")
            helpText: qsTr("开启后拖动框选比较 ROI（画布为十字光标）；Esc、重置视图或再次点击退出。\nAlt+拖动仍可直接框选；Shift+拖动放大所选区域；未开启时默认拖动为平移，滚轮以光标为中心缩放。")
            onClicked: control.roiSelectMode = !control.roiSelectMode
        }
    }

    component CanvasActionButton: ReviewActionButton {
        // Pointer clicks leave the canvas as the keyboard target. Keyboard entry holds the row
        // open until focus moves away, including while it is off the pointer's wake area.
        focusPolicy: Qt.TabFocus
    }

    component ViewCommandButton: CanvasActionButton {
        id: commandButton

        Accessible.name: text
        Accessible.description: helpText
        width: commandLabel.implicitWidth + 16
        height: Theme.hitAreaMinimum
        leftPadding: 8
        rightPadding: 8
        topPadding: 0
        bottomPadding: 0
        contentItem: Label {
            id: commandLabel

            text: commandButton.text
            color: commandButton.hovered ? control.primaryTextColor : control.mutedTextColor
            font.pixelSize: Theme.fontCaption
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: Theme.radiusMicro
            color: commandButton.hovered ? Theme.oscGlassHover : Theme.oscGlass
            // DS-01: the U12 keyboard-only ring through the shared predicate.
            border.width: FocusRing.keyboardFocusRing(commandButton) ? 2 : 1
            border.color: FocusRing.keyboardFocusRing(commandButton) ? Theme.focus : (commandButton.hovered ? Theme.borderHover : Theme.oscBorder)
        }
    }

    Rectangle {
        id: differenceUnavailableOverlay

        objectName: "differenceUnavailableOverlay"
        visible: control.differenceUnavailableDetail.length > 0
        width: Math.min(parent.width - 48, 460)
        height: unavailableColumn.implicitHeight + 32
        radius: Theme.radiusSmall
        // A missing frame or an inexact pairing is a limit of the material, not a failure.
        color: Theme.warningPanel
        border.color: Theme.warningBorder
        border.width: 1
        z: 40
        // A source missing this frame is a limit of the material, and this panel is the only place
        // that says which source it is. Without a name the pane simply looks empty to a screen
        // reader, and an empty pane reads as a defect in the tool rather than in the material.
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("差异不可用。%1").arg(control.differenceUnavailableDetail)
        anchors.centerIn: parent

        Column {
            id: unavailableColumn

            width: parent.width - 32
            spacing: 6
            anchors.centerIn: parent

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("差异不可用")
                color: control.primaryTextColor
                font.pixelSize: Theme.fontStageTitle
                font.weight: Font.DemiBold
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                wrapMode: Text.WordWrap
                text: control.differenceUnavailableDetail
                color: Theme.warningText
                font.pixelSize: Theme.fontCompact
            }
        }
    }

    Rectangle {
        id: inexactDifferenceBanner

        objectName: "inexactDifferenceBanner"
        // Dual difference aggregates the two rendered panes' reasons into one note (the active
        // pair selector may describe a pair the canvas is not showing).
        readonly property string effectiveInexactReason: control.dualDifferenceMode && control.dualDifferenceInexactDetail.length > 0 ? control.dualDifferenceInexactDetail : control.inexactReason

        visible: control.chromeVisible && control.differenceMode && effectiveInexactReason.length > 0
        radius: Theme.radiusSubtle
        // A pairing that is not exact changes how the picture may be read, so the banner has to be audible.
        Accessible.role: Accessible.StaticText
        Accessible.name: qsTr("对比非精确对应：%1").arg(inexactDifferenceBanner.effectiveInexactReason)
        color: Theme.warningPanel
        border.color: Theme.warningBorder
        border.width: 1
        height: inexactBannerText.implicitHeight + 10
        width: Math.min(parent.width - 24, inexactBannerText.implicitWidth + 20)
        z: 20
        anchors {
            top: frameErrorBanner.visible ? frameErrorBanner.bottom : parent.top
            topMargin: frameErrorBanner.visible ? 8 : control.stageBannerTop
            horizontalCenter: parent.horizontalCenter
        }

        Text {
            id: inexactBannerText

            width: Math.max(0, parent.width - 20)
            elide: Text.ElideRight
            text: qsTr("⚠️ 对比非精确对应：%1").arg(inexactDifferenceBanner.effectiveInexactReason)
            color: Theme.warningText
            font.pixelSize: Theme.fontCaption
            font.weight: Font.DemiBold
            anchors.centerIn: parent

            HoverHandler {
                id: inexactReasonHover
            }
            VcsToolTip {
                visible: inexactReasonHover.hovered && inexactBannerText.truncated
                text: inexactBannerText.text
            }
        }
    }

    Rectangle {
        id: candidateDifferenceBanner

        objectName: "candidateDifferenceBanner"
        // The banner says the difference shown is a candidate pairing, which changes what the
        // whitened pixels mean.
        Accessible.role: Accessible.StaticText
        Accessible.name: candidateBannerText.text
        visible: control.chromeVisible && control.differenceMode && !control.dualDifferenceMode && control.selectedDifferenceEdge && Boolean(control.selectedDifferenceEdge.isCandidateOnlyDifference)
        radius: Theme.radiusSubtle
        color: Theme.panel
        border.color: Theme.borderHover
        border.width: 1
        height: candidateBannerText.implicitHeight + 10
        width: Math.min(parent.width - 24, candidateBannerText.implicitWidth + 20)
        z: 20
        anchors {
            top: inexactDifferenceBanner.visible ? inexactDifferenceBanner.bottom : (frameErrorBanner.visible ? frameErrorBanner.bottom : parent.top)
            topMargin: inexactDifferenceBanner.visible || frameErrorBanner.visible ? 8 : control.stageBannerTop
            horizontalCenter: parent.horizontalCenter
        }

        Text {
            id: candidateBannerText

            text: qsTr("ℹ️ 候选差异，不代表质量优劣")
            color: Theme.accentText
            font.pixelSize: Theme.fontCaption
            font.weight: Font.DemiBold
            anchors.centerIn: parent
        }
    }

    Item {
        id: surfaceLabels

        visible: control.chromeVisible
        z: 10
        anchors {
            fill: parent
            margins: control.chromeVisible ? 1 : 0
        }

        Repeater {
            id: surfaceLabelRepeater

            objectName: "surfaceLabelRepeater"
            model: dualVideoSurface.sourcePanelRects

            delegate: Rectangle {
                id: surfaceLabel

                required property int index
                required property var modelData
                objectName: "surfaceLabel"
                property int sourceSlot: Number(modelData.slot)

                readonly property real panelWidth: Number(modelData.width)
                readonly property bool wipeBadge: control.wipeMode
                readonly property bool showFilename: !control.singleMode && !wipeBadge && panelWidth >= 160
                readonly property bool compactBadge: control.singleMode || wipeBadge || panelWidth < 160

                visible: wipeBadge || control.singleMode || panelWidth >= 80
                x: wipeBadge ? (Number(modelData.slot) === control.differenceFirstSlot ? 12 : parent.width - width - 12) : Number(modelData.x) + 12
                y: Number(modelData.y) + 12
                // The plate hugs the file name (46 px letter column + 10 px end inset) and only
                // elides once the name outgrows the panel or the 280 px cap.
                width: compactBadge ? 44 : Math.min(280, Math.max(80, panelWidth - 24), Math.max(80, surfaceLabelMeasure.implicitWidth + 56))
                height: compactBadge ? 36 : 42
                radius: Theme.radiusSmall
                color: Theme.oscGlass
                border.width: 1
                border.color: Theme.sourceBorder(surfaceLabel.sourceSlot)

                Rectangle {
                    objectName: "surfaceLabelSwatch"
                    width: 26
                    height: 26
                    radius: Theme.radiusMicro
                    color: Theme.sourceColor(surfaceLabel.sourceSlot)
                    anchors {
                        left: parent.left
                        leftMargin: surfaceLabel.compactBadge ? 9 : 8
                        verticalCenter: parent.verticalCenter
                    }

                    Text {
                        anchors.centerIn: parent
                        text: String.fromCharCode(65 + Number(surfaceLabel.modelData.slot))
                        color: Theme.sourceInk
                        font.bold: true
                        font.pixelSize: Theme.fontCompact
                    }
                }

                // Measures the name without being constrained by the plate: the plate's width is
                // derived from this, so reading implicitWidth off the elided, parent-anchored Text
                // closed a width loop here (the plate and its label sized each other).
                Text {
                    id: surfaceLabelMeasure

                    visible: false
                    text: surfaceLabelName.text
                    font: surfaceLabelName.font
                }

                Text {
                    id: surfaceLabelName

                    visible: surfaceLabel.showFilename
                    text: {
                        if (control.dualDifferenceMode) {
                            const refLetter = String.fromCharCode(65 + control.referenceSourceIndex);
                            const candLetter = String.fromCharCode(65 + surfaceLabel.sourceSlot);
                            return qsTr("差异：%1 ↔ %2 (参考)").arg(candLetter).arg(refLetter);
                        }
                        const parent = control.sourceParentLabel(surfaceLabel.sourceSlot);
                        const name = control.sourceFilename(surfaceLabel.sourceSlot);
                        return parent.length > 0 ? "%1 (%2)".arg(name).arg(parent) : name;
                    }
                    color: control.primaryTextColor
                    font.pixelSize: Theme.fontSecondary
                    elide: Text.ElideMiddle
                    anchors {
                        left: parent.left
                        leftMargin: 46
                        right: parent.right
                        rightMargin: 10
                        verticalCenter: parent.verticalCenter
                    }

                    HoverHandler {
                        id: surfaceLabelNameHover
                    }

                    VcsToolTip {
                        visible: surfaceLabelNameHover.hovered && control.sourceFullPath(surfaceLabel.sourceSlot).length > 0
                        text: control.sourceFullPath(surfaceLabel.sourceSlot)
                    }
                }
            }
        }
    }

    Rectangle {
        id: frameErrorBanner

        objectName: "frameErrorBanner"
        width: Math.min(parent.width - 48, 720)
        height: frameErrorBannerColumn.implicitHeight + 20
        radius: Theme.radiusSubtle
        visible: control.frameErrorBannerVisible
        color: Theme.errorPanel
        border.color: Theme.errorBorder
        z: 40
        // The banner means an open failed while the previous frame stays on stage. Announcing the
        // symptom ("the frame did not change") hides the cause from a screen reader, so the name
        // leads with the failure and then names it.
        Accessible.name: qsTr("无法打开文件。%1").arg(control.errorDetail)
        anchors {
            top: parent.top
            topMargin: control.stageBannerTop
            horizontalCenter: parent.horizontalCenter
        }

        Column {
            id: frameErrorBannerColumn

            width: parent.width - 28
            spacing: 3
            anchors.centerIn: parent

            Text {
                width: parent.width
                text: qsTr("帧未变化")
                color: Theme.errorText
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
            }

            Text {
                objectName: "frameErrorBannerDetail"
                width: parent.width
                text: control.errorDetail
                color: control.primaryTextColor
                font.pixelSize: Theme.fontSecondary
                wrapMode: Text.Wrap
            }
        }
    }

    Rectangle {
        id: statusOverlay

        objectName: "statusOverlay"
        width: Math.min(parent.width - 48, 560)
        height: overlayColumn.implicitHeight + 32
        radius: Theme.radiusOverlay
        visible: control.overlayVisible
        color: control.hasErrors && !control.busy ? Theme.errorPanel : Theme.oscGlass
        border.color: control.hasErrors && !control.busy ? Theme.errorBorder : Theme.oscBorder
        anchors.centerIn: parent

        Column {
            id: overlayColumn

            width: parent.width - 36
            spacing: Theme.spaceMain
            anchors.centerIn: parent

            BusyIndicator {
                width: 34
                height: 34
                running: control.busy && control.currentFrame < 0
                visible: running
                anchors.horizontalCenter: parent.horizontalCenter
                Accessible.name: qsTr("加载中")
            }

            Text {
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: control.overlayTitle
                Accessible.role: Accessible.StaticText
                Accessible.name: control.overlayTitle
                color: control.hasErrors && !control.busy ? Theme.errorText : control.primaryTextColor
                font.pixelSize: Theme.fontStageTitle
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
            }

            Text {
                objectName: "statusDetail"
                Accessible.role: Accessible.StaticText
                Accessible.name: control.overlayDetail
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: control.overlayDetail
                color: control.mutedTextColor
                font.pixelSize: Theme.fontSecondary
                lineHeight: Theme.lineHeightCompact
                wrapMode: Text.Wrap
            }
        }
    }

    // V01 "全景 + 局部": the local windows are renderer-side extra draws of the same presented
    // frame set. Every ROI and transform input is the surface's own state, so the windows share
    // one ROI and follow zoom/pan/source switches by construction; only the window zoom and the
    // staged content rects live here. Declared last so its controls sit above the navigation
    // MouseArea. Entering or leaving the preset never seeks, changes GT or playback: the only
    // state it owns is the window zoom percent.
    RoiTripletStrip {
        id: roiTripletStrip

        objectName: "roiTripletStrip"
        visible: control.roiTripletStageActive
        enabled: visible
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            margins: control.chromeVisible ? 1 : 0
        }
        height: visible ? Math.max(LayoutMetrics.localStripMinimumHeight, control.height * LayoutMetrics.clampLocalStripShare(control.roiTripletStripShare)) : 0
        // qmllint disable incompatible-type
        // ComparisonSurface is runtime-registered, so qmllint cannot see it derives Item.
        sourceItem: dualVideoSurface
        // qmllint enable incompatible-type
        sourceCount: control.sourceCount
        sourceLabels: control.sourceNames
        roiEnabled: dualVideoSurface.roiEnabled
        zoomPercent: control.roiTripletZoomPercent
        // Shared sampling preference, not a second knob: the pixel mode pins nearest, auto
        // mirrors the surface's own nearest rule against the window zoom (the threshold comes
        // from the surface, so the two cannot drift), smooth stays bilinear. 适配ROI (0) keeps
        // the smooth default.
        smoothSampling: dualVideoSurface.videoFilterMode !== control.videoFilterPixelValue && !(dualVideoSurface.videoFilterMode === control.videoFilterAutoValue && control.roiTripletZoomPercent >= dualVideoSurface.autoNearestThresholdPercent)
        // Published footage extents chrome; resolved by the same pure geometry the renderer
        // draws with.
        windowRects: dualVideoSurface.roiTripletWindowRects
        onZoomStepRequested: percent => control.roiTripletZoomPercent = percent
        // Phase-3 local-window drag: the strip reports logical-pixel deltas, the surface owns
        // the window->source geometry (rotation and magnification included) in one place.
        onRoiPanRequested: (slot, deltaLogicalX, deltaLogicalY) => dualVideoSurface.panRoiByLocalWindowPixels(slot, deltaLogicalX, deltaLogicalY)
    }

    // U01: the local strip's drag splitter, on the strip's top edge. Dragging up enlarges the
    // strip's share of the workspace; the clamp keeps the share in the 28-40 % band, so the
    // panorama can neither crush the locals nor swallow the workspace.
    MouseArea {
        id: roiTripletStripSplitter

        objectName: "roiTripletStripSplitter"
        visible: control.roiTripletStageActive
        enabled: visible
        z: 60
        height: 8
        cursorShape: Qt.SizeVerCursor
        anchors {
            left: parent.left
            right: parent.right
            bottom: roiTripletStrip.top
            bottomMargin: -roiTripletStripSplitter.height / 2
        }

        property real dragStartShare: 0

        onPressed: mouse => {
            roiTripletStripSplitter.dragStartShare = control.roiTripletStripShare;
            mouse.accepted = true;
        }
        onPositionChanged: mouse => {
            if (!roiTripletStripSplitter.pressed)
                return;
            const workspaceHeight = Math.max(1.0, control.height);
            control.roiTripletStripShare = LayoutMetrics.clampLocalStripShare(roiTripletStripSplitter.dragStartShare - (mouse.y - roiTripletStripSplitter.height / 2) / workspaceHeight);
        }
    }

    // qmllint disable incompatible-type
    // ComparisonSurface is runtime-registered, so qmllint cannot see the target derives Item.
    Binding {
        // The strip stages each window cell's content rect (surface item coordinates) and the
        // renderer turns it into an additional draw of the presented frame set. A hidden strip
        // stages an empty list, so no stale local draw can outlive the preset.
        target: dualVideoSurface
        property: "roiTripletWindows"
        value: roiTripletStrip.stagedWindows
    }
    // qmllint enable incompatible-type
}
