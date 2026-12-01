pragma ComponentBehavior: Bound

import QtQuick
import "."

// The full-window scrim shown while a drag hovers the workspace. It carries the two intents the
// product has: a drop on the empty canvas opens/appends, a drop on a source chip replaces that
// source (I01). Presentation only - Main.qml owns the DropArea and decides when a drag is
// acceptable - so the scrim can be instantiated and read without a shell around it.
Rectangle {
    id: control

    required property bool active
    required property color accentColor
    required property color primaryTextColor
    required property color mutedTextColor

    objectName: "workspaceDropOverlay"
    visible: control.active
    // The DropArea behind it keeps receiving the drag; the scrim must never eat the events.
    enabled: false
    color: Theme.dropScrim
    border.width: 3
    border.color: control.accentColor

    Column {
        spacing: 10
        anchors.centerIn: parent

        Text {
            objectName: "workspaceDropOverlayTitle"
            text: qsTr("松开即可在 CompareStation 中打开")
            color: control.primaryTextColor
            font.pixelSize: Theme.fontDropOverlayTitle
            font.bold: true
            anchors.horizontalCenter: parent.horizontalCenter
        }
        Text {
            objectName: "workspaceDropOverlayHint"
            // I01: the overlay must tell the two drop intents apart - a drop on the empty canvas
            // opens/appends, a drop on a source chip replaces that source.
            text: qsTr("1–3 个视频或图片 · 拖到源卡片上替换该源")
            color: control.mutedTextColor
            font.pixelSize: Theme.fontBody
            anchors.horizontalCenter: parent.horizontalCenter
        }
    }
}
