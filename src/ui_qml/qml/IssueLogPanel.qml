pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// The issue log panel: the recorded-issue list with its status line, per-row restore and
// diagnostic-card entry points, and the capture/clear commands. Extracted from Main.qml so
// the shell keeps the wiring rather than the panel layout; every shell read became an
// explicit property or signal, so the panel dependency surface is its declared API.
Rectangle {
    id: control

    required property bool open
    required property var model
    required property color primaryTextColor
    required property color mutedTextColor

    signal closeRequested
    signal captureRequested
    signal nearbyFramesRequested(int index)
    signal restoreRequested(var payload)

    objectName: "issueLogPanel"
    visible: control.open && control.model
    z: 60
    width: 320
    color: Theme.panel
    border.color: Theme.menuBorder
    border.width: 1
    radius: Theme.radiusSubtle
    anchors {
        top: parent.top
        topMargin: 48
        right: parent.right
        rightMargin: 16
        bottom: parent.bottom
        bottomMargin: 80
    }

    Column {
        anchors.fill: parent
        anchors.margins: 10
        spacing: Theme.spaceMain

        Row {
            width: parent.width
            spacing: Theme.spaceMain

            Text {
                text: qsTr("问题记录")
                color: control.primaryTextColor
                font.pixelSize: Theme.fontBody
                font.weight: Font.DemiBold
                anchors.verticalCenter: parent.verticalCenter
            }
            Item {
                width: parent.width - 160
                height: 1
            }
            ReviewActionButton {
                objectName: "issueLogCloseButton"
                text: qsTr("关闭")
                onClicked: control.closeRequested()
            }
        }

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: control.model ? control.model.statusText : ""
            color: control.mutedTextColor
            font.pixelSize: Theme.fontSecondary
            objectName: "issueLogStatusText"
        }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            visible: control.model && control.model.lastError.length > 0
            text: control.model ? control.model.lastError : ""
            color: Theme.errorText
            font.pixelSize: Theme.fontSecondary
            objectName: "issueLogErrorText"
        }

        ListView {
            id: issueLogList

            objectName: "issueLogList"
            width: parent.width
            height: parent.height - 120
            clip: true
            model: control.model ? control.model.count : 0
            delegate: Rectangle {
                id: issueLogRow

                required property int index

                readonly property var issueInfo: control.model ? control.model.issueAt(issueLogRow.index) : null
                readonly property bool rowHasInterval: Boolean(issueInfo && issueInfo.hasInterval)

                width: issueLogList.width
                height: 48
                color: Theme.raisedPanel
                border.color: Theme.border
                radius: Theme.radiusMicro

                Column {
                    anchors {
                        left: parent.left
                        leftMargin: 6
                        right: diagButton.visible ? diagButton.left : parent.right
                        rightMargin: 6
                        verticalCenter: parent.verticalCenter
                    }

                    Text {
                        text: issueLogRow.issueInfo ? String(issueLogRow.issueInfo.summary || "") : ""
                        color: control.primaryTextColor
                        font.pixelSize: Theme.fontBody
                        elide: Text.ElideRight
                        width: parent.width
                    }

                    Text {
                        text: issueLogRow.issueInfo ? String(issueLogRow.issueInfo.note || "") : ""
                        color: control.mutedTextColor
                        font.pixelSize: Theme.fontSecondary
                        elide: Text.ElideRight
                        width: parent.width
                    }
                }

                ReviewActionButton {
                    id: diagButton

                    objectName: "issueLogDiagnosticButton"
                    visible: issueLogRow.rowHasInterval
                    text: qsTr("诊断卡")
                    implicitHeight: 24
                    implicitWidth: 54
                    anchors {
                        right: parent.right
                        rightMargin: 6
                        verticalCenter: parent.verticalCenter
                    }
                    onClicked: control.nearbyFramesRequested(issueLogRow.index)
                }

                MouseArea {
                    anchors {
                        left: parent.left
                        top: parent.top
                        bottom: parent.bottom
                        right: diagButton.visible ? diagButton.left : parent.right
                    }
                    onClicked: {
                        if (!control.model)
                            return;

                        // IssueLogController::restoreIssue already emits restoreRequested,
                        // and the Connections block below is the single entry that runs the
                        // restore. Applying the returned payload here as well would open
                        // the recorded sources twice from one click.
                        control.model.restoreIssue(issueLogRow.index);
                    }
                }
            }
        }

        Row {
            width: parent.width
            spacing: Theme.spaceMain

            ReviewActionButton {
                objectName: "issueLogCaptureButton"
                text: qsTr("记录当前")
                onClicked: control.captureRequested()
            }
            ReviewActionButton {
                objectName: "issueLogClearButton"
                text: qsTr("清空")
                onClicked: control.model && control.model.clearIssues()
            }
        }
    }

    Connections {
        target: control.model
        function onRestoreRequested(payload) {
            control.restoreRequested(payload);
        }
    }
}
