pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs as NativeDialogs
import "VcsTheme.js" as Theme

// Lossless range-clip export: destination picker, progress, cancel.
//
// The dialog stays deliberately spare. A stream copy has almost nothing to configure — codec,
// resolution and frame rate all come from the source — so the only real decision is where the
// file goes, and the only thing worth explaining is the keyframe alignment that a lossless cut
// implies. The two caveat lines are the honest version of that, kept visible rather than hidden
// in a tooltip: a clip that starts a little before the in point or runs a few frames past the out
// point looks like a bug until the reason is on screen.
Item {
    id: control

    objectName: "clipExportDialog"

    // Clip-export controller from the composition root. Null in lightweight QML-only harnesses,
    // where the dialog simply never opens.
    required property var service

    // Idle source/range/name readouts re-read the session snapshot; running readouts share the
    // captured job. They only NOTIFY on stateChanged, while the range lives on the shell, so an in point
    // never notifies this dialog. Bumping rangeRevision on every open forces the bindings below
    // to re-read the current range; without that the dialog would repeat the last export's range.
    property int rangeRevision: 0

    readonly property bool busy: control.service ? Boolean(control.service.busy) : false
    readonly property real progress: control.service ? Math.max(0, Math.min(1, Number(control.service.progress))) : 0
    // Mirrors the readout on the transport chip so both entry points agree while the export runs.
    readonly property int progressPercent: Math.round(control.progress * 100)
    readonly property string rangeSummary: {
        control.rangeRevision;
        return control.service ? String(control.service.rangeSummary) : "";
    }
    readonly property string fileName: {
        control.rangeRevision;
        return control.service ? String(control.service.suggestedFileName) : "";
    }
    readonly property string sourcePath: {
        control.rangeRevision;
        return control.service ? String(control.service.sourcePath) : "";
    }
    readonly property string sourceFileName: control.sourcePath.split(/[\\/]/).pop()
    readonly property string statusText: control.service ? String(control.service.lastStatus) : ""
    readonly property string failureDetail: control.service ? String(control.service.lastFailureDetail) : ""
    readonly property string outputPath: control.service ? String(control.service.lastOutputPath) : ""
    readonly property bool dialogVisible: dialog.visible

    function open() {
        control.rangeRevision += 1;
        dialog.open();
    }

    function close() {
        dialog.close();
    }

    // Read from the controller on every open rather than bound once: the session, and with it the
    // source folder and the range, can change between two exports, and a stale destination is
    // worse than no suggestion at all.
    function suggestedTarget() {
        return control.service ? control.service.suggestedTarget() : "";
    }

    // Opens the native save dialog on the source folder with the suggested clip name.
    function chooseTarget() {
        if (control.busy || !control.service)
            return;

        targetDialog.currentFile = control.suggestedTarget();

        targetDialog.open();
    }

    NativeDialogs.FileDialog {
        id: targetDialog

        objectName: "clipExportTargetDialog"
        title: qsTr("导出区间片段")
        fileMode: NativeDialogs.FileDialog.SaveFile
        nameFilters: [qsTr("视频文件 (*.mp4 *.mkv *.mov *.avi *.m4v)"), qsTr("所有文件 (*)")]
        onAccepted: {
            const picked = selectedFile && selectedFile.toString().length > 0 ? selectedFile : currentFile;

            if (control.service && picked && picked.toString().length > 0)
                control.service.exportRange(picked);
        }
    }

    Popup {
        id: dialog

        objectName: "clipExportPopup"
        // Keyboard-ownership marker read by Main.qml's focus walk (same contract as VcsMenu):
        // while this modal popup holds focus, workspace shortcuts stay inert instead of acting
        // on the session behind the dialog.
        property bool popupInputContext: true
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        popupType: Popup.Item
        modal: true
        dim: true
        focus: true
        padding: 0
        width: Math.min(460, (parent ? parent.width : 800) - 48)
        // Vertical budget at the 640 px window minimum. 48 px keeps the shell clear of the
        // window edges; the body scrolls inside whatever is left after header and footer.
        readonly property real shellMaxHeight: Math.max(320, (parent ? parent.height : 640) - 48)
        // Closing while an export runs is allowed on purpose: the work continues on the worker
        // thread, the transport chip keeps showing progress, and the outcome is reported through
        // the action-feedback channel (intent toast with the chrome up, HUD when hidden), so
        // nobody has to babysit a dialog.
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        Overlay.modal: Rectangle {
            color: Theme.modalScrim
        }

        background: Rectangle {
            color: Theme.menu
            radius: Theme.radiusMedium
            border.width: 1
            border.color: Theme.menuBorder
        }

        contentItem: Item {
            implicitWidth: 412
            implicitHeight: shellColumn.implicitHeight

            Column {
                id: shellColumn

                width: parent.width

                Rectangle {
                    id: headerBar

                    width: parent.width
                    height: 48
                    color: Theme.panel
                    radius: Theme.radiusMedium

                    Rectangle {
                        height: 10
                        color: parent.color
                        anchors {
                            left: parent.left
                            right: parent.right
                            bottom: parent.bottom
                        }
                    }

                    Row {
                        anchors {
                            left: parent.left
                            leftMargin: 20
                            verticalCenter: parent.verticalCenter
                        }
                        spacing: 10

                        Text {
                            text: qsTr("导出区间片段")
                            color: Theme.primaryText
                            font.pixelSize: Theme.fontSubheading
                            font.weight: Font.DemiBold
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            implicitWidth: streamCopyText.implicitWidth + 12
                            implicitHeight: 20
                            radius: Theme.radiusMicro
                            color: Theme.successPanel
                            border.width: 1
                            border.color: Theme.successBorder

                            Text {
                                id: streamCopyText
                                anchors.centerIn: parent
                                text: qsTr("无损流拷贝 · Stream Copy")
                                font.pixelSize: Theme.fontCaption
                                font.weight: Font.DemiBold
                                color: Theme.success
                            }
                        }
                    }
                }

                // Header and footer stay pinned; only the body scrolls. The shell used to take
                // the whole column height, so a wrapped FFmpeg failure detail or taller text
                // metrics could push 选择位置… past the window edge with no way to reach it.
                Flickable {
                    id: bodyScroll

                    objectName: "clipExportBodyScroll"
                    width: parent.width
                    height: Math.max(0, Math.min(bodyColumn.implicitHeight + 28, dialog.shellMaxHeight - headerBar.height - footerBar.height))
                    contentWidth: width
                    contentHeight: bodyColumn.implicitHeight + 28
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: VcsScrollBar {}

                    Column {
                        id: bodyColumn

                        x: 20
                        y: 16
                        width: bodyScroll.width - 40
                        spacing: 12

                        // Structured Metadata Card
                        Rectangle {
                            width: parent.width
                            implicitHeight: infoCol.implicitHeight + 18
                            radius: Theme.radiusSubtle
                            color: Theme.window
                            border.width: 1
                            border.color: Theme.border

                            Column {
                                id: infoCol
                                width: parent.width - 20
                                anchors.centerIn: parent
                                spacing: Theme.spaceMain

                                Column {
                                    width: parent.width
                                    spacing: Theme.spaceMicro

                                    Text {
                                        objectName: "clipExportSourceRole"
                                        text: control.busy ? qsTr("正在导出（时间线主源）") : qsTr("待导出源（时间线主源）")
                                        color: Theme.mutedText
                                        font.pixelSize: Theme.fontSecondary
                                    }

                                    Text {
                                        objectName: "clipExportSourceName"
                                        width: parent.width
                                        text: control.sourceFileName.length > 0 ? control.sourceFileName : qsTr("（不可导出）")
                                        textFormat: Text.PlainText
                                        color: Theme.primaryText
                                        font.pixelSize: Theme.fontCompact
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideMiddle
                                        Accessible.name: qsTr("导出源（时间线主源）：%1").arg(control.sourcePath)
                                        ToolTip.visible: sourceHover.hovered && control.sourcePath.length > 0
                                        ToolTip.text: control.sourcePath

                                        HoverHandler {
                                            id: sourceHover
                                        }
                                    }
                                }

                                Row {
                                    spacing: Theme.spaceMain
                                    width: parent.width

                                    Text {
                                        text: qsTr("导出区间：")
                                        color: Theme.mutedText
                                        font.pixelSize: Theme.fontSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }

                                    Text {
                                        width: parent.width - 70
                                        text: control.rangeSummary.length > 0 ? control.rangeSummary : qsTr("未设区间")
                                        color: Theme.primaryText
                                        font.pixelSize: Theme.fontCompact
                                        font.weight: Font.DemiBold
                                        elide: Text.ElideRight
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }

                                Row {
                                    width: parent.width
                                    spacing: Theme.spaceMain

                                    Text {
                                        text: qsTr("建议文件：")
                                        color: Theme.mutedText
                                        font.pixelSize: Theme.fontSecondary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }

                                    Text {
                                        width: parent.width - 70
                                        text: control.fileName.length > 0 ? control.fileName : qsTr("（待选择）")
                                        color: control.fileName.length > 0 ? Theme.primaryText : Theme.mutedText
                                        font.family: Theme.fontFamilyMono
                                        font.pixelSize: Theme.fontSecondary
                                        elide: Text.ElideMiddle
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                            }
                        }

                        // Progress replaces nothing: the range and the file name stay readable while
                        // the export runs, so cancelling is an informed decision rather than a guess.
                        Item {
                            width: parent.width
                            height: 18
                            visible: control.busy

                            Rectangle {
                                id: progressTrack

                                width: parent.width - 48
                                height: 8
                                radius: Theme.radiusMicro
                                color: Theme.control
                                anchors.verticalCenter: parent.verticalCenter

                                Rectangle {
                                    width: Math.round(progressTrack.width * control.progress)
                                    height: parent.height
                                    radius: Theme.radiusMicro
                                    color: Theme.accent
                                }
                            }

                            Text {
                                text: control.progressPercent + "%"
                                color: Theme.accentText
                                font.pixelSize: Theme.fontCaption
                                font.weight: Font.DemiBold
                                anchors {
                                    right: parent.right
                                    verticalCenter: parent.verticalCenter
                                }
                            }
                        }

                        Text {
                            objectName: "clipExportResultHeading"
                            width: parent.width
                            visible: control.statusText.length > 0 || control.outputPath.length > 0
                            text: control.busy ? qsTr("当前导出状态") : qsTr("上次导出结果")
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontSecondary
                        }

                        Text {
                            width: parent.width
                            visible: control.statusText.length > 0
                            text: control.statusText
                            color: control.failureDetail.length > 0 ? Theme.error : (control.outputPath.length > 0 ? Theme.success : Theme.mutedText)
                            font.pixelSize: Theme.fontSecondary
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            objectName: "clipExportOutputPath"
                            width: parent.width
                            visible: control.outputPath.length > 0
                            text: control.outputPath
                            color: Theme.mutedText
                            font.family: Theme.fontFamilyMono
                            font.pixelSize: Theme.fontCaption
                            elide: Text.ElideMiddle
                        }

                        // The adapter's own words, kept verbatim and only shown when an export
                        // actually failed: a translated summary would hide what FFmpeg rejected.
                        Text {
                            width: parent.width
                            visible: control.failureDetail.length > 0
                            text: control.failureDetail
                            color: Theme.warning
                            font.pixelSize: Theme.fontCaption
                            wrapMode: Text.WordWrap
                        }

                        // Keyframe & Stream Copy Information Card
                        Rectangle {
                            width: parent.width
                            implicitHeight: tipCol.implicitHeight + 16
                            radius: Theme.radiusSubtle
                            color: Theme.raisedPanel
                            border.width: 1
                            border.color: Theme.controlBorder

                            Column {
                                id: tipCol
                                width: parent.width - 20
                                anchors.centerIn: parent
                                spacing: Theme.spaceMicro

                                Text {
                                    text: qsTr("ℹ️ 无损剪辑特性说明：")
                                    color: Theme.accentText
                                    font.pixelSize: Theme.fontCaption
                                    font.weight: Font.DemiBold
                                }

                                Text {
                                    width: parent.width
                                    text: qsTr("• 无损流拷贝保持原始编码、分辨率与帧率。\n• 起点会对齐到前一个关键帧，片段可能比入点稍早开始；B 帧素材的结尾可能多出几帧参考帧。要精确成帧需要重新编码，尚未提供。")
                                    color: Theme.mutedText
                                    font.pixelSize: Theme.fontCaption
                                    lineHeight: Theme.lineHeightBody
                                    wrapMode: Text.WordWrap
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    id: footerBar

                    width: parent.width
                    height: footerRow.implicitHeight + 24
                    color: Theme.panel
                    radius: Theme.radiusMedium

                    Rectangle {
                        height: 10
                        color: parent.color
                        anchors {
                            left: parent.left
                            right: parent.right
                            top: parent.top
                        }
                    }

                    Row {
                        id: footerRow

                        spacing: Theme.spaceMain
                        anchors {
                            right: parent.right
                            rightMargin: 12
                            verticalCenter: parent.verticalCenter
                        }

                        ReviewActionButton {
                            objectName: "clipExportCancelButton"
                            visible: control.busy
                            text: qsTr("停止导出")
                            implicitWidth: 96
                            implicitHeight: 30
                            leftPadding: 12
                            rightPadding: 12
                            onClicked: {
                                if (control.service)
                                    control.service.cancelExport();
                            }
                        }

                        ReviewActionButton {
                            objectName: "clipExportCloseButton"
                            text: qsTr("关闭")
                            implicitWidth: 84
                            implicitHeight: 30
                            leftPadding: 12
                            rightPadding: 12
                            onClicked: dialog.close()
                        }

                        ReviewActionButton {
                            objectName: "clipExportChooseButton"
                            text: qsTr("选择位置…")
                            prominent: true
                            enabled: !control.busy && control.service !== null
                            implicitWidth: 112
                            implicitHeight: 30
                            leftPadding: 12
                            rightPadding: 12
                            onClicked: control.chooseTarget()
                        }
                    }
                }
            }
        }
    }
}
