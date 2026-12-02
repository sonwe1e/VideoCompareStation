pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."
import "LayoutMetrics.js" as LayoutMetrics
import "FocusRing.js" as FocusRing

Rectangle {
    id: control

    required property var controller
    required property var preferences
    // V-07 pair-metrics projection from the composition root; optional so standalone QML
    // tests (no metrics service) keep instantiating the inspector without warnings.
    property var metrics: null
    // U03 terminology projection from the composition root's message catalog; nullable so
    // standalone harnesses keep working, with the raw technical value as the fallback.
    property var messageCatalog: null
    // D01 timing diagnostics projection from the composition root; optional so standalone QML
    // tests keep instantiating the inspector without warnings.
    property var timingDiagnostics: null
    required property var session
    required property color borderColor
    required property color primaryTextColor
    required property color mutedTextColor
    required property bool singleMode
    required property int sourceCount
    required property bool wipeMode
    required property bool differenceMode
    required property bool analysisGridMode
    required property var differenceEdges
    required property var sourceIdentities
    required property int differenceEdge
    required property int referenceSourceIndex
    required property bool differenceThresholdEnabled
    required property int differenceThresholdCode
    required property int differenceThresholdPolicy
    required property real wipePosition
    required property bool roiEnabled
    required property bool graphicsReady
    required property bool dropFrameTimecode
    required property int currentFrame
    required property int inFrame
    required property int outFrame
    required property bool rangePlaybackActive

    signal differenceEdgeRequested(int edge)
    signal referenceRequested(string sourceIdentity)
    signal differenceThresholdEnabledRequested(bool enabled)
    signal differenceThresholdCodeRequested(int code)
    signal differenceThresholdPolicyRequested(int policy)
    signal wipePositionRequested(real position)
    signal resetViewportRequested
    signal clearRoiRequested
    signal dropFrameTimecodeRequested(bool enabled)
    signal inPointRequested
    signal outPointRequested
    signal clearRangeRequested
    signal rangeLoopToggleRequested
    signal closeRequested

    // E01/E02: the presentation capability probe builds its own hidden window, D3D11 device and
    // swap chain on the controller's worker thread, so it is requested here — when the
    // diagnostics surface is actually opened — instead of on the startup critical path. Detailed
    // diagnostics sampling likewise runs only while this surface is open: closing stops the
    // observer ingest and the refresh timer inside the controller, leaving trace sinks alone.
    // Guarded property access keeps plain-object stand-ins (contract-test mocks) warning-free.
    readonly property bool timingPageVisible: visible && contentLoader.status === Loader.Ready && effectiveTab === 1
    onTimingPageVisibleChanged: control.syncTimingDiagnostics()
    onTimingDiagnosticsChanged: control.syncTimingDiagnostics()

    function syncTimingDiagnostics() {
        const diag = control.timingDiagnostics;
        if (!diag) {
            return;
        }
        if (diag.monitoring !== undefined) {
            diag.monitoring = control.timingPageVisible;
        }
        if (control.timingPageVisible && diag.requestPresentationProbe !== undefined) {
            diag.requestPresentationProbe();
        }
    }

    objectName: "tabbedInspector"
    // U01: the default clamps to the panel-width token band; Main.qml drives the live,
    // user-draggable width through the same clamp.
    width: LayoutMetrics.clampInspectorWidth(Theme.inspectorWidthDefault)
    color: Theme.panel
    border.color: control.borderColor

    // Alignment lives in the Analyze menu, so the tab order is Compare / Review / Info. In
    // single-source mode the Compare tab hides and the effective index must still land on Review.
    // The tab tree below is instantiated on first visibility (contentLoader); until then
    // there is no tab bar, so the effective tab reads as the Review tab the panel restores.
    // qmllint disable missing-property
    readonly property int effectiveTab: contentLoader.item ? contentLoader.item.effectiveTabIndex : 1
    // qmllint enable missing-property

    function differenceEdgeIndex(preferenceValue) {
        for (let index = 0; index < control.differenceEdges.length; ++index) {
            if (Number(control.differenceEdges[index].preferenceValue) === Number(preferenceValue))
                return index;
        }
        return 0;
    }

    // Read-only rows for the current frame's pair metrics. The metric identity comes from the
    // service (cpu-rgb-absolute-v1); the UI never invents its own formula name or numbers.
    // The bad-pixel row names the shared channel policy; the scope note distinguishes the
    // independent converted buffers from the pixels sampled by the on-screen highlight.
    function metricsThresholdPolicyName() {
        if (control.metrics === null)
            return "";
        const policy = Number(control.metrics.thresholdPolicy);
        if (policy === 0)
            return qsTr("亮度");
        if (policy === 2)
            return qsTr("全部通道");
        return qsTr("任一通道");
    }

    function metricsRows() {
        if (control.metrics === null || !control.metrics.available)
            return [];
        if (control.metrics.errorKey.length > 0)
            return [[qsTr("状态"), qsTr("指标不可用")]];
        if (!control.metrics.hasCurrentSample)
            return [[qsTr("状态"), control.metrics.sampling ? qsTr("采样中…") : qsTr("未采样")]];
        if (!control.metrics.currentComparable)
            return [[qsTr("状态"), qsTr("当前帧不可比")]];
        const psnr = control.metrics.currentPsnrDb >= 999.0 ? qsTr("∞（完全一致）") : control.metrics.currentPsnrDb.toFixed(2) + qsTr(" dB");
        const ratioPercent = control.metrics.currentMismatchRatio * 100.0;
        const ratioText = ratioPercent >= 0.01 ? ratioPercent.toFixed(2) + "%" : "< 0.01%";
        const mismatchRow = [qsTr("坏点占比（%1 ≥ 阈值 %2）").arg(metricsThresholdPolicyName()).arg(control.metrics.threshold), ratioText];
        const rows = [[qsTr("平均绝对差 MAE"), control.metrics.currentMae.toFixed(3)], [qsTr("均方误差 MSE"), control.metrics.currentMse.toFixed(3)], [qsTr("峰值信噪比 PSNR"), psnr], [qsTr("最大绝对差"), control.metrics.currentMaxAbsError.toFixed(0)], mismatchRow, [qsTr("坏点数"), String(control.metrics.currentMismatchPixels)], [qsTr("参与像素"), String(control.metrics.currentPixelCount)]];
        if (control.controller && control.controller.currentInexactReason && control.controller.currentInexactReason.length > 0)
            rows.unshift([qsTr("对齐/采样说明"), control.controller.currentInexactReason]);
        return rows;
    }

    component DarkTabButton: TabButton {
        id: darkTabButton

        // 32 px of label plus the tab bar's 4 px padding is the 40 px chrome row; only the
        // height grows, the width each tab receives is unchanged.
        implicitHeight: 32
        leftPadding: 10
        rightPadding: 10
        topPadding: 0
        bottomPadding: 0

        contentItem: Text {
            text: darkTabButton.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
            color: darkTabButton.checked ? Theme.primaryText : (darkTabButton.hovered ? Theme.primaryText : Theme.mutedText)
            font.pixelSize: Theme.fontSecondary
            font.weight: darkTabButton.checked ? Font.DemiBold : Font.Normal
        }

        background: Rectangle {
            radius: Theme.radiusSmall
            color: darkTabButton.checked ? "transparent" : (darkTabButton.down ? Theme.fluentPressed : (darkTabButton.hovered ? Theme.fluentHover : "transparent"))
            // Keyboard focus must be visible on the quiet tab chrome, same contract as the
            // compare mode buttons: a 2 px focus hairline when the tab holds focus.
            // DS-01: the U12 keyboard-only ring through the shared predicate.
            border.width: FocusRing.keyboardFocusRing(darkTabButton) ? 2 : 0
            border.color: Theme.focus

            Motion {
                id: motion
            }

            Behavior on color {
                ColorAnimation {
                    easing.type: motion.settle
                    duration: motion.duration(Theme.animationFast)
                }
            }

            // Xcode-style tab: the underline alone marks the active tab; the label weight and
            // colour carry the rest, so the row stays quiet.
            Rectangle {
                visible: darkTabButton.checked
                height: 2
                radius: Theme.radiusHairline
                color: Theme.accent
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                    leftMargin: 10
                    rightMargin: 10
                }
            }
        }
    }

    component DarkCheckBox: CheckBox {
        id: darkCheckBox

        leftPadding: 0
        spacing: Theme.spaceMain

        contentItem: Text {
            text: darkCheckBox.text
            font.pixelSize: Theme.fontSecondary
            color: darkCheckBox.enabled ? Theme.primaryText : Theme.disabledText
            verticalAlignment: Text.AlignVCenter
            leftPadding: darkCheckBox.indicator.width + darkCheckBox.spacing
        }

        indicator: Rectangle {
            x: darkCheckBox.leftPadding
            y: darkCheckBox.height / 2 - height / 2
            implicitWidth: 16
            implicitHeight: 16
            radius: Theme.radiusMicro
            color: darkCheckBox.checked ? Theme.accent : Theme.raisedPanel
            border.color: darkCheckBox.checked ? Theme.accent : (darkCheckBox.hovered ? Theme.accent : Theme.menuBorder)
            border.width: 1

            // Local Motion instance (see ImageWorkspace's InspectorTabButton): a cross-scope
            // id resolves at runtime but trips qmllint's unqualified-access gate.
            Motion {
                id: motion
            }

            Behavior on color {
                ColorAnimation {
                    easing.type: motion.settle
                    duration: motion.duration(Theme.animationFast)
                }
            }

            Text {
                anchors.centerIn: parent
                text: darkCheckBox.checked ? "✓" : ""
                color: Theme.inverseText
                font.pixelSize: Theme.fontMicro
                font.bold: true
            }
        }
    }

    // The tab tree is instantiated on first visibility and stays resident afterwards: a closed
    // inspector is dead chrome on the startup path. anchors.fill keeps the loaded tree at
    // the full panel geometry regardless of Loader sizing semantics.
    Loader {
        id: contentLoader

        anchors.fill: parent

        property bool contentReady: false

        active: control.visible || contentReady

        onLoaded: contentReady = true

        sourceComponent: inspectorContent
    }

    Component {
        id: inspectorContent

        Item {
            // Forwarded to control.effectiveTab; before the content exists the panel reports
            // the Review tab, which is also what single mode restores.
            readonly property int effectiveTabIndex: control.singleMode && tabs.currentIndex < 1 ? 1 : tabs.currentIndex

            TabBar {
                id: tabs

                objectName: "inspectorTabBar"
                anchors.left: parent.left
                anchors.right: inspectorCloseButton.left
                anchors.rightMargin: 4
                implicitHeight: 40
                padding: 4
                background: Rectangle {
                    // UX-20: the panel's own surface, not the floating-surface colour. Measured
                    // docked at 1440x900, this 40 px strip used to be #333333 - lighter than both
                    // neighbours (the #202020 chrome above it and the #252525 body below), i.e.
                    // the brightest large surface in an auxiliary panel. The tab idiom already
                    // marks the active tab with its accent underline and label weight ("the row
                    // stays quiet" below), so the filled strip was weight without a job.
                    color: Theme.panel

                    Rectangle {
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                        height: 1
                        color: Theme.border
                    }
                }
                DarkTabButton {
                    objectName: "compareTabButton"
                    visible: !control.singleMode
                    text: qsTr("对比")
                }
                DarkTabButton {
                    objectName: "reviewTabButton"
                    text: qsTr("播放")
                }
                DarkTabButton {
                    objectName: "infoTabButton"
                    text: qsTr("信息")
                }
            }

            VcsToolButton {
                id: inspectorCloseButton

                objectName: "inspectorCloseButton"
                property bool blocksGlobalMediaShortcuts: true
                text: "×"
                helpText: qsTr("关闭检查器")
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: tabs.verticalCenter
                onClicked: control.closeRequested()
            }

            StackLayout {
                currentIndex: control.effectiveTab
                anchors {
                    top: tabs.bottom
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }

                Flickable {
                    clip: true
                    contentHeight: compareColumn.implicitHeight + 28

                    Column {
                        id: compareColumn

                        width: parent.width - 28
                        spacing: 10
                        x: 14
                        y: 14

                        Label {
                            text: qsTr("对比")
                            color: control.primaryTextColor
                            font.pixelSize: Theme.fontGroupTitle
                            font.weight: Font.DemiBold
                        }

                        // Workspace redesign §9: the compare page reads as named groups -
                        // 对齐 (mode, per-pair times, inexactness), then the comparison
                        // objects, then 差异参数, then the metrics table. Group captions use
                        // the muted caption face so they organize without shouting.
                        Label {
                            text: qsTr("对齐")
                            color: control.mutedTextColor
                            font.pixelSize: Theme.fontCaption
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: qsTr("对齐方式")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            id: alignmentModeCombo
                            objectName: "inspectorAlignmentModeCombo"
                            width: parent.width
                            model: [qsTr("按帧号 (1:1)"), qsTr("按时间 (PTS)"), qsTr("人工锚点")]
                            currentIndex: control.controller ? control.controller.alignmentMode : 0
                            onActivated: index => {
                                if (control.controller)
                                    control.controller.setAlignmentMode(index);
                            }
                        }

                        Rectangle {
                            id: activePairTimeBlock
                            objectName: "activePairTimeBlock"
                            visible: Boolean(control.controller && control.controller.activePairTimeInfo && control.controller.activePairTimeInfo.aligned)
                            width: parent.width
                            height: visible ? activePairTimeColumn.implicitHeight + Theme.spaceGroup * 2 : 0
                            radius: Theme.radiusSmall
                            color: Theme.panelElevated
                            border.color: Theme.border
                            border.width: 1

                            readonly property var pairInfo: control.controller ? control.controller.activePairTimeInfo : ({})
                            readonly property int pSlot: pairInfo && pairInfo.primarySlot !== undefined ? Number(pairInfo.primarySlot) : 0
                            readonly property int sSlot: pairInfo && pairInfo.secondarySlot !== undefined ? Number(pairInfo.secondarySlot) : 1
                            readonly property int pFrame: pairInfo && pairInfo.primaryFrame !== undefined ? Number(pairInfo.primaryFrame) : -1
                            readonly property int sFrame: pairInfo && pairInfo.secondaryFrame !== undefined ? Number(pairInfo.secondaryFrame) : -1
                            readonly property real pPts: pairInfo && pairInfo.primaryPtsMs !== undefined ? Number(pairInfo.primaryPtsMs) : 0.0
                            readonly property real sPts: pairInfo && pairInfo.secondaryPtsMs !== undefined ? Number(pairInfo.secondaryPtsMs) : 0.0
                            readonly property real delta: pairInfo && pairInfo.deltaMs !== undefined ? Number(pairInfo.deltaMs) : 0.0

                            Column {
                                id: activePairTimeColumn
                                spacing: 5
                                x: Theme.spaceGroup
                                y: Theme.spaceGroup
                                width: parent.width - Theme.spaceGroup * 2

                                Label {
                                    text: qsTr("对比对时间与帧号")
                                    color: control.mutedTextColor
                                    font.pixelSize: Theme.fontCaption
                                    font.weight: Font.DemiBold
                                }

                                RowLayout {
                                    width: parent.width
                                    Label {
                                        text: qsTr("源 %1（基准）").arg(String.fromCharCode(65 + activePairTimeBlock.pSlot))
                                        color: Theme.sourceColor(activePairTimeBlock.pSlot)
                                        font.pixelSize: Theme.fontCaption
                                        font.weight: Font.DemiBold
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: qsTr("第 %1 帧 (%2 ms)").arg(activePairTimeBlock.pFrame + 1).arg(activePairTimeBlock.pPts.toFixed(2))
                                        color: control.primaryTextColor
                                        font.pixelSize: Theme.fontCaption
                                        font.family: Theme.fontFamilyMono
                                    }
                                }

                                RowLayout {
                                    width: parent.width
                                    Label {
                                        text: qsTr("源 %1（对比）").arg(String.fromCharCode(65 + activePairTimeBlock.sSlot))
                                        color: Theme.sourceColor(activePairTimeBlock.sSlot)
                                        font.pixelSize: Theme.fontCaption
                                        font.weight: Font.DemiBold
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: qsTr("第 %1 帧 (%2 ms)").arg(activePairTimeBlock.sFrame + 1).arg(activePairTimeBlock.sPts.toFixed(2))
                                        color: control.primaryTextColor
                                        font.pixelSize: Theme.fontCaption
                                        font.family: Theme.fontFamilyMono
                                    }
                                }

                                RowLayout {
                                    width: parent.width
                                    visible: Math.abs(activePairTimeBlock.delta) > 0.001
                                    Label {
                                        text: qsTr("时间偏差 Δ")
                                        color: control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                    }
                                    Item {
                                        Layout.fillWidth: true
                                    }
                                    Label {
                                        text: qsTr("%1 ms").arg((activePairTimeBlock.delta >= 0 ? "+" : "") + activePairTimeBlock.delta.toFixed(2))
                                        color: Math.abs(activePairTimeBlock.delta) > 1.0 ? Theme.warning : control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                        font.family: Theme.fontFamilyMono
                                    }
                                }
                            }
                        }

                        Rectangle {
                            id: inexactReasonBlock
                            objectName: "inspectorInexactReasonBlock"
                            visible: Boolean(control.controller && control.controller.currentInexactReason && control.controller.currentInexactReason.length > 0)
                            width: parent.width
                            height: visible ? inexactReasonCol.implicitHeight + Theme.spaceGroup * 2 : 0
                            radius: Theme.radiusSmall
                            // This block is the only place the reason for an inexact pairing is written down.
                            Accessible.role: Accessible.StaticText
                            Accessible.name: qsTr("无法精确对应原因。%1").arg(control.controller ? control.controller.currentInexactReason : "")
                            color: Theme.warningPanel
                            border.color: Theme.warningBorder
                            border.width: 1

                            Column {
                                id: inexactReasonCol
                                spacing: 6
                                x: Theme.spaceGroup
                                y: Theme.spaceGroup
                                width: parent.width - Theme.spaceGroup * 2

                                Label {
                                    text: qsTr("⚠️ 无法精确对应原因")
                                    color: Theme.warning
                                    font.pixelSize: Theme.fontCaption
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    width: parent.width
                                    text: control.controller ? control.controller.currentInexactReason : ""
                                    color: Theme.warningText
                                    font.pixelSize: Theme.fontCaption
                                    wrapMode: Text.Wrap
                                }
                            }
                        }

                        Label {
                            text: qsTr("对比对")
                            visible: pairCombo.visible
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            id: pairCombo
                            visible: control.sourceCount === 3 && (control.wipeMode || control.differenceMode || control.analysisGridMode)
                            width: parent.width
                            model: control.differenceEdges
                            textRole: "displayLabel"
                            currentIndex: control.differenceEdgeIndex(control.differenceEdge)
                            onActivated: index => {
                                if (index >= 0 && index < control.differenceEdges.length)
                                    control.differenceEdgeRequested(Number(control.differenceEdges[index].preferenceValue));
                            }
                        }
                        Label {
                            visible: pairCombo.visible && control.differenceEdges.length > 0 && Boolean(control.differenceEdges[pairCombo.currentIndex] && control.differenceEdges[pairCombo.currentIndex].isCandidateOnlyDifference)
                            text: qsTr("ℹ️ 候选差异，不代表对参考的质量优劣")
                            color: Theme.accentText
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.WordWrap
                            width: parent.width
                        }

                        Label {
                            text: qsTr("参考源")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            width: parent.width
                            model: control.controller ? control.controller.sources : null
                            textRole: "filename"
                            currentIndex: Math.max(0, control.referenceSourceIndex)
                            onActivated: index => {
                                if (index >= 0 && index < control.sourceIdentities.length)
                                    control.referenceRequested(String(control.sourceIdentities[index]));
                            }
                        }

                        // §9 差异参数 group: metric, gain, resampling kernel and threshold
                        // are one named cluster, separate from the alignment facts above.
                        Label {
                            visible: control.differenceMode
                            text: qsTr("差异参数")
                            color: control.mutedTextColor
                            font.pixelSize: Theme.fontCaption
                            font.weight: Font.DemiBold
                        }
                        Label {
                            visible: control.differenceMode
                            text: qsTr("差异度量")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            visible: control.differenceMode
                            width: parent.width
                            model: [qsTr("RGB 绝对值"), qsTr("亮度"), qsTr("色度"), qsTr("热力图"), qsTr("精确平面"), qsTr("带符号相减"), qsTr("高亮")]
                            currentIndex: Math.min(6, Number(control.preferences.differenceMetric))
                            onActivated: index => control.preferences.differenceMetric = index
                        }

                        Label {
                            visible: control.differenceMode
                            // The task name for the same setting; the property stays
                            // `preferences.differenceGain` (storage name, not user vocabulary).
                            text: qsTr("差异放大")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            visible: control.differenceMode
                            width: parent.width
                            model: [qsTr("1×"), qsTr("2×"), qsTr("4×"), qsTr("8×"), qsTr("16×")]
                            currentIndex: Number(control.preferences.differenceGain)
                            onActivated: index => control.preferences.differenceGain = index
                        }

                        Label {
                            visible: control.differenceMode
                            // Recent-neighbour / bilinear / bicubic: this dropdown picks the
                            // resampling kernel for the difference view, not a look.
                            text: qsTr("缩放采样")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            visible: control.differenceMode
                            width: parent.width
                            model: [qsTr("最近邻"), qsTr("双线性"), qsTr("双三次")]
                            currentIndex: Number(control.preferences.differenceFilter)
                            onActivated: index => control.preferences.differenceFilter = index
                        }

                        DarkCheckBox {
                            visible: control.differenceMode
                            text: qsTr("阈值")
                            checked: control.differenceThresholdEnabled
                            onToggled: control.differenceThresholdEnabledRequested(checked)
                        }
                        ReviewOffsetSpinBox {
                            id: thresholdSpinBox

                            objectName: "differenceThresholdSpinBox"
                            visible: control.differenceMode && control.differenceThresholdEnabled
                            width: parent.width
                            from: 0
                            to: 255
                            value: control.differenceThresholdCode
                            editable: true
                            Accessible.name: qsTr("差异阈值（8 位码值）")
                            onValueModified: {
                                control.differenceThresholdCodeRequested(value);
                                // The same threshold drives the GPU highlight and the CPU bad-pixel
                                // count so "阈值" means one thing across both readouts.
                                if (control.metrics !== null)
                                    control.metrics.threshold = value;
                            }
                        }
                        ToolbarCombo {
                            visible: control.differenceMode && control.differenceThresholdEnabled
                            width: parent.width
                            model: [qsTr("亮度"), qsTr("任一通道"), qsTr("全部通道")]
                            currentIndex: control.differenceThresholdPolicy
                            onActivated: index => {
                                control.differenceThresholdPolicyRequested(index);
                                // Share the policy selection with CPU statistics, just like the
                                // threshold above; the two paths can sample different RGB values.
                                if (control.metrics !== null)
                                    control.metrics.thresholdPolicy = index;
                            }
                        }

                        // V-07 current-frame pair metrics. Read-only projection of the independent
                        // metrics service; values arrive asynchronously, so transient states
                        // ("sampling", "not comparable") are honest instead of stale numbers.
                        Rectangle {
                            objectName: "metricsReadoutBlock"

                            visible: control.differenceMode && control.metrics !== null && control.metrics.available
                            width: parent.width
                            height: visible ? metricsColumn.implicitHeight + Theme.spaceGroup * 2 : 0
                            radius: Theme.radiusSmall
                            color: Theme.panelElevated
                            border.color: Theme.border
                            border.width: 1

                            Column {
                                id: metricsColumn

                                spacing: 6
                                x: Theme.spaceGroup
                                y: Theme.spaceGroup
                                width: parent.width - Theme.spaceGroup * 2

                                Label {
                                    text: qsTr("当前帧指标 · %1").arg(control.metrics ? control.metrics.metricId : "")
                                    color: Theme.accent
                                    font.pixelSize: Theme.fontCaption
                                    font.weight: Font.DemiBold
                                }

                                Label {
                                    objectName: "metricsScopeNote"
                                    width: metricsColumn.width
                                    text: qsTr("解码转换后的全帧 RGBA8 RGB 值（忽略 Alpha），非原始码值；10 位输入也按 8 位统计。ROI、视图缩放、显示旋转／重采样及显示增益不改变统计，不等同当前屏幕差异。")
                                    color: control.mutedTextColor
                                    font.pixelSize: Theme.fontCaption
                                    wrapMode: Text.Wrap
                                }

                                Repeater {
                                    model: control.metricsRows()

                                    delegate: RowLayout {
                                        id: metricsRow

                                        required property var modelData

                                        width: metricsColumn.width
                                        spacing: Theme.spaceMain

                                        Label {
                                            Layout.fillWidth: true
                                            text: metricsRow.modelData[0]
                                            color: control.mutedTextColor
                                            font.pixelSize: Theme.fontCaption
                                            elide: Text.ElideRight
                                        }

                                        Label {
                                            text: metricsRow.modelData[1]
                                            color: control.primaryTextColor
                                            font.pixelSize: Theme.fontCaption
                                            font.family: Theme.fontFamilyMono
                                        }
                                    }
                                }
                            }
                        }

                        Label {
                            visible: control.wipeMode
                            text: qsTr("分割线位置 · %1%").arg(Math.round(control.wipePosition * 100))
                            color: control.mutedTextColor
                        }
                        Slider {
                            id: wipeSlider

                            visible: control.wipeMode
                            width: parent.width
                            from: 0
                            to: 1
                            value: control.wipePosition
                            padding: 6
                            onMoved: control.wipePositionRequested(value)

                            background: Rectangle {
                                x: wipeSlider.leftPadding + (wipeSlider.horizontal ? 0 : (wipeSlider.availableWidth - width) / 2)
                                y: wipeSlider.topPadding + (wipeSlider.horizontal ? (wipeSlider.availableHeight - height) / 2 : 0)
                                width: wipeSlider.horizontal ? wipeSlider.availableWidth : implicitWidth
                                height: wipeSlider.horizontal ? implicitHeight : wipeSlider.availableHeight
                                implicitWidth: 200
                                implicitHeight: 4
                                radius: Theme.radiusNano
                                color: Theme.menuBorder

                                Rectangle {
                                    y: wipeSlider.horizontal ? 0 : wipeSlider.visualPosition * parent.height
                                    width: wipeSlider.horizontal ? wipeSlider.position * parent.width : 4
                                    height: wipeSlider.horizontal ? 4 : wipeSlider.position * parent.height
                                    radius: Theme.radiusNano
                                    color: Theme.accent
                                }
                            }

                            handle: Rectangle {
                                x: wipeSlider.leftPadding + (wipeSlider.horizontal ? wipeSlider.visualPosition * (wipeSlider.availableWidth - width) : (wipeSlider.availableWidth - width) / 2)
                                y: wipeSlider.topPadding + (wipeSlider.horizontal ? (wipeSlider.availableHeight - height) / 2 : wipeSlider.visualPosition * (wipeSlider.availableHeight - height))
                                implicitWidth: 16
                                implicitHeight: 16
                                radius: Theme.radiusSmall
                                color: Theme.primaryText
                                // DS-01: the emphasis ladder keeps its shape, but the
                                // keyboard step must use the U12 predicate - a mouse press on
                                // a Slider gives it focus and used to light the 3 px step.
                                // The accent outline itself is the handle's permanent identity,
                                // not a focus colour (DS-02): recolouring it would read as
                                // "always focused".
                                border.width: wipeSlider.pressed ? 4 : (FocusRing.keyboardFocusRing(wipeSlider) ? 3 : 2.5)
                                border.color: Theme.accent
                            }
                        }

                        ReviewActionButton {
                            width: parent.width
                            implicitHeight: 34
                            text: qsTr("重置缩放和平移")
                            helpText: qsTr("恢复完整画面视图。")
                            onClicked: control.resetViewportRequested()
                        }
                        ReviewActionButton {
                            visible: control.roiEnabled
                            width: parent.width
                            implicitHeight: 34
                            text: qsTr("清除 ROI")
                            helpText: qsTr("移除当前关注的区域。")
                            onClicked: control.clearRoiRequested()
                        }
                    }
                }

                Flickable {
                    clip: true
                    contentHeight: reviewColumn.implicitHeight + 28

                    Column {
                        id: reviewColumn

                        width: parent.width - 28
                        spacing: 10
                        x: 14
                        y: 14

                        Label {
                            text: qsTr("播放")
                            color: control.primaryTextColor
                            font.pixelSize: Theme.fontGroupTitle
                            font.weight: Font.DemiBold
                        }
                        Label {
                            text: qsTr("画面控件")
                            color: control.mutedTextColor
                        }
                        ToolbarCombo {
                            width: parent.width
                            model: [qsTr("按需"), qsTr("固定"), qsTr("自动隐藏"), qsTr("隐藏")]
                            currentIndex: control.preferences && Number(control.preferences.oscMode) >= 0 ? Number(control.preferences.oscMode) + 1 : 0
                            onActivated: index => control.preferences.oscMode = index - 1
                        }
                        DarkCheckBox {
                            visible: control.controller && control.controller.dropFrameTimecodeAvailable
                            text: checked ? qsTr("丢帧时间码（DF）") : qsTr("非丢帧时间码（NDF）")
                            checked: control.dropFrameTimecode
                            onToggled: control.dropFrameTimecodeRequested(checked)
                        }
                        Label {
                            text: qsTr("区间起点：%1").arg(control.inFrame >= 0 ? control.inFrame + 1 : "—")
                            color: control.mutedTextColor
                        }
                        Label {
                            text: qsTr("区间终点：%1").arg(control.outFrame >= 0 ? control.outFrame + 1 : "—")
                            color: control.mutedTextColor
                        }

                        GridLayout {
                            width: parent.width
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 8

                            ReviewActionButton {
                                objectName: "setInButton"
                                Layout.fillWidth: true
                                implicitHeight: 34
                                text: qsTr("设置区间起点")
                                helpText: qsTr("将区间起点设为当前帧（I，入点）。")
                                enabled: control.currentFrame >= 0
                                onClicked: control.inPointRequested()
                            }
                            ReviewActionButton {
                                objectName: "setOutButton"
                                Layout.fillWidth: true
                                implicitHeight: 34
                                text: qsTr("设置区间终点")
                                helpText: qsTr("将区间终点设为当前帧（O，出点）。")
                                enabled: control.currentFrame >= 0
                                onClicked: control.outPointRequested()
                            }
                            ReviewActionButton {
                                objectName: "clearRangeButton"
                                Layout.fillWidth: true
                                implicitHeight: 34
                                text: qsTr("清除区间")
                                helpText: qsTr("清除区间起点、区间终点和循环播放。")
                                enabled: control.inFrame >= 0 || control.outFrame >= 0
                                onClicked: control.clearRangeRequested()
                            }
                            ReviewActionButton {
                                objectName: "loopRangeButton"
                                Layout.fillWidth: true
                                implicitHeight: 34
                                text: control.rangePlaybackActive ? qsTr("停止循环") : qsTr("循环区间")
                                helpText: qsTr("切换选中区间的播放。")
                                enabled: control.inFrame >= 0 && control.outFrame >= control.inFrame
                                onClicked: control.rangeLoopToggleRequested()
                            }
                        }

                        Label {
                            text: qsTr("标记图例")
                            color: control.primaryTextColor
                            font.weight: Font.DemiBold
                        }
                        Flow {
                            objectName: "timelineMarkerLegend"
                            width: parent.width
                            spacing: 12

                            Repeater {
                                objectName: "timelineMarkerLegendEntries"
                                // The labels come from the one shared mapping the timeline tooltip
                                // and the OSC hover readout also use, so a kind cannot be named
                                // differently in the legend than on the timeline itself.
                                model: [
                                    {
                                        kind: "missing",
                                        label: Theme.timelineMarkerLabel("missing")
                                    },
                                    {
                                        kind: "duplicate",
                                        label: Theme.timelineMarkerLabel("duplicate")
                                    },
                                    {
                                        kind: "extra",
                                        label: Theme.timelineMarkerLabel("extra")
                                    },
                                    {
                                        kind: "anchor",
                                        label: Theme.timelineMarkerLabel("anchor")
                                    },
                                    {
                                        kind: "low-confidence",
                                        label: Theme.timelineMarkerLabel("low-confidence")
                                    }
                                ]

                                delegate: Row {
                                    id: legendEntry
                                    required property var modelData
                                    objectName: "timelineMarkerLegendEntry-" + modelData.kind
                                    // Swatch-to-label gap on the main step: the legend is a list of
                                    // entries, not a control's internal padding.
                                    spacing: Theme.spaceMain

                                    Rectangle {
                                        objectName: "timelineMarkerLegendSwatch-" + legendEntry.modelData.kind
                                        width: 10
                                        height: 10
                                        radius: Theme.radiusNano
                                        anchors.verticalCenter: parent.verticalCenter
                                        // Share the timeline renderer's mapping, including its neutral fallback.
                                        color: Theme.timelineMarkerColor(legendEntry.modelData.kind)
                                    }
                                    Label {
                                        objectName: "timelineMarkerLegendLabel-" + legendEntry.modelData.kind
                                        text: legendEntry.modelData.label
                                        color: control.mutedTextColor
                                    }
                                }
                            }
                        }
                        Label {
                            objectName: "timelineMarkerLegendNote"
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: qsTr("低置信度、待复核和已拒绝区间共用中性色；悬停时间轴标记可查看类型与置信度。")
                            color: control.mutedTextColor
                        }
                        Label {
                            objectName: "markerOverflowNotice"
                            // Says that some alignment markers are not on the timeline - a limit of
                            // the view, invisible to anyone who cannot see the row.
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text
                            width: parent.width
                            visible: Boolean(control.controller) && Number(control.controller.alignmentTimelineMarkerOverflowCount) > 0
                            wrapMode: Text.WordWrap
                            text: qsTr("时间轴上未显示其余 %1 个对齐标记。").arg(Number(control.controller.alignmentTimelineMarkerOverflowCount))
                            color: Theme.warning
                        }

                        // 呈现时序与卡顿诊断 (D01 / M2)
                        Rectangle {
                            id: timingCard
                            readonly property var sessionTiming: control.timingDiagnostics && control.timingDiagnostics.sessionEpoch === control.controller?.sessionEpoch ? control.timingDiagnostics : null
                            objectName: "timingDiagnosticsCard"
                            visible: Boolean(control.timingDiagnostics)
                            width: parent.width
                            height: timingCol.implicitHeight + Theme.spaceGroup * 2
                            radius: Theme.radiusSmall
                            color: Theme.panelElevated
                            border.color: Theme.border
                            border.width: 1

                            Column {
                                id: timingCol
                                width: parent.width - Theme.spaceGroup * 2
                                x: Theme.spaceGroup
                                y: Theme.spaceGroup
                                spacing: Theme.spaceMain

                                RowLayout {
                                    width: parent.width
                                    // Same step as the card's own rows (timingCol above).
                                    spacing: Theme.spaceMain

                                    Label {
                                        text: qsTr("呈现时序与卡顿诊断")
                                        color: control.primaryTextColor
                                        font.pixelSize: Theme.fontCompact
                                        font.weight: Font.DemiBold
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        id: liveBadge
                                        objectName: "timingLiveBadge"
                                        implicitWidth: liveText.implicitWidth + 10
                                        implicitHeight: 18
                                        radius: Theme.radiusMicro
                                        color: timingCard.sessionTiming && timingCard.sessionTiming.hasActivePlayback ? Theme.successPanel : Theme.control
                                        border.width: 1
                                        border.color: timingCard.sessionTiming && timingCard.sessionTiming.hasActivePlayback ? Theme.successBorder : Theme.controlBorder

                                        Text {
                                            id: liveText
                                            anchors.centerIn: parent
                                            text: timingCard.sessionTiming && timingCard.sessionTiming.hasActivePlayback ? qsTr("实时采样") : qsTr("就绪")
                                            color: timingCard.sessionTiming && timingCard.sessionTiming.hasActivePlayback ? Theme.success : control.mutedTextColor
                                            font.pixelSize: Theme.fontCaption
                                            font.bold: true
                                        }
                                    }
                                }

                                // 间接显示驱动警示横幅
                                Rectangle {
                                    id: indirectWarningBanner
                                    objectName: "timingIndirectWarningBanner"
                                    visible: Boolean(control.timingDiagnostics && control.timingDiagnostics.isIndirectDisplayWarning)
                                    width: parent.width
                                    height: indirectWarningCol.implicitHeight + Theme.spaceMain * 2
                                    radius: Theme.radiusMicro
                                    // Timing numbers read differently in a remote session, and this is the only warning about it.
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: qsTr("间接显示驱动环境。检测到虚拟屏或远控环境，尚未确认系统呈现。")
                                    color: Theme.warningPanel
                                    border.width: 1
                                    border.color: Theme.warningBorder

                                    Column {
                                        id: indirectWarningCol
                                        width: parent.width - Theme.spaceMain * 2
                                        x: Theme.spaceMain
                                        y: Theme.spaceMain
                                        spacing: 6

                                        Text {
                                            text: qsTr("⚠️ 间接显示驱动环境")
                                            color: Theme.warningText
                                            font.pixelSize: Theme.fontCaption
                                            font.bold: true
                                        }

                                        Text {
                                            width: parent.width
                                            wrapMode: Text.WordWrap
                                            text: qsTr("检测到虚拟屏/远控环境，尚未确认系统呈现。耗时反映应用调度与提交。")
                                            color: Theme.warningText
                                            font.pixelSize: Theme.fontSecondary
                                        }
                                    }
                                }

                                // 丢帧统计行
                                RowLayout {
                                    width: parent.width

                                    Text {
                                        text: qsTr("本轮播放器跳过")
                                        color: control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                        Layout.fillWidth: true
                                    }

                                    Rectangle {
                                        id: skipBadge
                                        objectName: "timingDroppedFramesBadge"
                                        readonly property real skipped: Number(control.controller?.playbackRunSkippedFrameSets || 0)
                                        readonly property bool measured: skipped > 0 || Number(control.controller?.playbackRunPresentedFrames || 0) > 0
                                        implicitWidth: dropCountText.implicitWidth + 12
                                        implicitHeight: 18
                                        radius: Theme.radiusMicro
                                        color: skipped > 0 ? Theme.warningPanel : (measured ? Theme.successPanel : Theme.control)
                                        border.width: 1
                                        border.color: skipped > 0 ? Theme.warningBorder : (measured ? Theme.successBorder : Theme.controlBorder)

                                        Text {
                                            id: dropCountText
                                            objectName: "timingSkippedFrameSetsText"
                                            anchors.centerIn: parent
                                            text: skipBadge.measured ? qsTr("%1 组").arg(skipBadge.skipped) : qsTr("尚无播放样本")
                                            color: skipBadge.skipped > 0 ? Theme.warningText : (skipBadge.measured ? Theme.success : control.mutedTextColor)
                                            font.pixelSize: Theme.fontCaption
                                            font.bold: true
                                        }
                                    }
                                }

                                GridLayout {
                                    width: parent.width
                                    columns: 3
                                    columnSpacing: Theme.spaceMain
                                    rowSpacing: Theme.spaceMicro

                                    TimingLabel {
                                        objectName: "timingUnitHeader"
                                        text: qsTr("耗时（ms）")
                                    }
                                    TimingColumn {
                                        objectName: "timingP95Header"
                                        text: qsTr("P95")
                                    }
                                    TimingColumn {
                                        objectName: "timingMaxHeader"
                                        text: qsTr("最大值")
                                    }

                                    TimingLabel {
                                        text: qsTr("解码")
                                    }
                                    TimingNumber {
                                        objectName: "timingDecodeLatencyText"
                                        text: timingCard.sessionTiming?.decodeLatencyP95Text ?? "—"
                                    }
                                    TimingNumber {
                                        objectName: "timingDecodeLatencyMaxText"
                                        text: timingCard.sessionTiming?.hasDecodeSamples ? timingCard.sessionTiming.decodeLatencyMaxMs.toFixed(1) : "—"
                                    }

                                    TimingLabel {
                                        text: qsTr("渲染调度")
                                    }
                                    TimingNumber {
                                        objectName: "timingRenderScheduleLatencyText"
                                        text: timingCard.sessionTiming?.renderScheduleP95Text ?? "—"
                                    }
                                    TimingNumber {
                                        objectName: "timingRenderScheduleLatencyMaxText"
                                        text: timingCard.sessionTiming?.hasRenderScheduleSamples ? timingCard.sessionTiming.renderScheduleMaxMs.toFixed(1) : "—"
                                    }

                                    TimingLabel {
                                        objectName: "timingDrawLabel"
                                        text: qsTr("绘制至确认")
                                    }
                                    TimingNumber {
                                        objectName: "timingDrawToAckLatencyText"
                                        text: timingCard.sessionTiming?.drawToAckP95Text ?? "—"
                                    }
                                    TimingNumber {
                                        objectName: "timingDrawToAckLatencyMaxText"
                                        text: timingCard.sessionTiming?.hasDrawToAckSamples ? timingCard.sessionTiming.drawToAckMaxMs.toFixed(1) : "—"
                                    }
                                }

                                // 驱动与呈现状态
                                RowLayout {
                                    width: parent.width

                                    Text {
                                        text: qsTr("呈现状态 / 驱动:")
                                        color: control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                        Layout.fillWidth: true
                                    }

                                    // U03: the row speaks the user-facing conclusion
                                    // ("尚未确认系统呈现"), while the tooltip keeps the raw
                                    // controller value for the technical detail.
                                    Text {
                                        id: presentationStatusValue

                                        objectName: "presentationStatusValue"
                                        text: control.timingDiagnostics ? (control.messageCatalog ? control.messageCatalog.presentationStatusText(control.timingDiagnostics.systemPresentationStatus) : qsTr("%1 (%2)").arg(control.timingDiagnostics.systemPresentationStatus).arg(control.timingDiagnostics.driverKind)) : "—"
                                        color: control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                        elide: Text.ElideRight

                                        HoverHandler {
                                            id: presentationStatusHover
                                        }

                                        VcsToolTip {
                                            text: control.timingDiagnostics ? qsTr("%1 (%2)").arg(control.timingDiagnostics.systemPresentationStatus).arg(control.timingDiagnostics.driverKind) : ""
                                            visible: presentationStatusHover.hovered && text.length > 0
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Flickable {
                    clip: true
                    contentHeight: infoColumn.implicitHeight + 28

                    Column {
                        id: infoColumn

                        width: parent.width - 28
                        spacing: 10
                        x: 14
                        y: 14

                        Label {
                            text: qsTr("媒体信息")
                            color: control.primaryTextColor
                            font.pixelSize: Theme.fontGroupTitle
                            font.weight: Font.DemiBold
                        }
                        Repeater {
                            objectName: "mediaInfoRepeater"
                            model: control.controller ? control.controller.sourceMediaInfo : []

                            Rectangle {
                                id: mediaCard

                                required property var modelData
                                width: infoColumn.width
                                height: mediaCardCol.implicitHeight + Theme.spaceGroup * 2
                                radius: Theme.radiusSmall
                                color: Theme.panelElevated
                                border.color: Theme.border
                                border.width: 1

                                Column {
                                    id: mediaCardCol
                                    width: parent.width - Theme.spaceGroup * 2
                                    x: Theme.spaceGroup
                                    y: Theme.spaceGroup
                                    spacing: 6

                                    RowLayout {
                                        width: parent.width
                                        spacing: 6

                                        Rectangle {
                                            implicitWidth: 18
                                            implicitHeight: 18
                                            radius: Theme.radiusMicro
                                            color: Theme.sourceBackground(Theme.slotForLabel(mediaCard.modelData.label))
                                            border.width: 1
                                            border.color: Theme.sourceBorder(Theme.slotForLabel(mediaCard.modelData.label))
                                            Text {
                                                anchors.centerIn: parent
                                                text: String(mediaCard.modelData.label || "")
                                                color: Theme.sourceColor(Theme.slotForLabel(mediaCard.modelData.label))
                                                font.pixelSize: Theme.fontCaption
                                                font.bold: true
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: String(mediaCard.modelData.filename || "")
                                            color: Theme.primaryText
                                            font.pixelSize: Theme.fontSecondary
                                            font.weight: Font.DemiBold
                                            elide: Text.ElideMiddle
                                        }
                                    }

                                    Label {
                                        id: mediaInfo
                                        width: parent.width
                                        wrapMode: Text.Wrap
                                        readonly property string decoderFallbackSuffix: mediaCard.modelData.decodeFallbackReason ? qsTr(" (%1)").arg(String(mediaCard.modelData.decodeFallbackReason)) : ""
                                        text: qsTr("%1 × %2 · %3 · %4 帧\n%5 · %6 · %7 位\n%8 · %9 · %10\n解码：%11%12 · 角色：%13").arg(Number(mediaCard.modelData.width)).arg(Number(mediaCard.modelData.height)).arg(String(mediaCard.modelData.frameRate)).arg(Number(mediaCard.modelData.frameCount)).arg(String(mediaCard.modelData.timingMode)).arg(String(mediaCard.modelData.codec)).arg(Number(mediaCard.modelData.bitDepth)).arg(String(mediaCard.modelData.pixelFormat)).arg(String(mediaCard.modelData.colorMatrix)).arg(String(mediaCard.modelData.colorRange)).arg(String(mediaCard.modelData.decodeBackend)).arg(decoderFallbackSuffix).arg(String(mediaCard.modelData.role))
                                        color: control.mutedTextColor
                                        font.pixelSize: Theme.fontCaption
                                    }
                                }
                            }
                        }
                        Label {
                            text: control.graphicsReady ? qsTr("D3D11 渲染就绪") : qsTr("图形设备不可用")
                            color: control.graphicsReady ? Theme.success : Theme.warning
                        }
                    }
                }
            }
        }
    }

    component TimingLabel: Text {
        color: control.mutedTextColor
        font.pixelSize: Theme.fontCaption
    }

    component TimingColumn: TimingLabel {
        // Both numeric columns share the available width independently
        // of the current sample, so live changes keep the same right edges.
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        Layout.preferredWidth: 1
        horizontalAlignment: Text.AlignRight
        wrapMode: Text.WrapAnywhere
    }

    component TimingNumber: TimingColumn {
        color: control.primaryTextColor
        font.pixelSize: Theme.fontSecondary
        font.family: Theme.fontFamilyMono
    }
}
