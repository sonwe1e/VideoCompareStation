pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// The shell's transient channel, bottom-right of the stage: the latest intent toast, the
// running/queued comparison request panel, the image-open progress row and the refused-open
// notice, stacked in that order. Placement (x/y, which stage corner) stays with the shell because
// it owns the stage geometry; this component owns what the four panels look like, how they stack
// and the cancel/dismiss verbs the user can press.
Column {
    id: control

    // Widest panel content the stage has room for. The shell derives it from the stage bounds and
    // the chrome state, so the channel never grows past the picture it describes.
    required property real noticeWidth
    // ReviewMessageCatalog (a QML singleton in production); injected so a component test can run
    // without the shell.
    property var messageCatalog
    // The shell's live text colours: the channel sits on the glass overlay, not on the panel theme.
    property color primaryTextColor: Theme.primaryText
    property color mutedTextColor: Theme.mutedText

    // -- what to show -------------------------------------------------------
    property string intentMessage: ""
    property var runningIntent: ({})
    property var queuedIntents: []
    property bool opening: false
    property string openingText: ""
    property string openFailureMessage: ""

    // -- what the user asked for -------------------------------------------
    signal cancelAllQueuedRequested
    signal cancelQueuedRequested(int intentId)
    signal cancelOpenRequested
    signal dismissOpenFailureRequested

    readonly property bool hasRunningIntent: Number((control.runningIntent || {}).id || 0) > 0

    objectName: "notificationStack"
    z: 990
    spacing: Theme.spaceMain

    Rectangle {
        objectName: "intentToast"
        visible: control.intentMessage.length > 0
        // The intent channel is how a refused or interrupted action explains itself - the mixed
        // selection rejection and the unsaved-edit warning both arrive here - so it has to be
        // announced, not only drawn on the glass.
        Accessible.role: Accessible.AlertMessage
        Accessible.name: control.intentMessage
        width: Math.min(control.noticeWidth, intentToastText.implicitWidth + 32)
        height: intentToastText.paintedHeight + 20
        radius: Theme.radiusLarge
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        anchors.right: parent.right

        Text {
            id: intentToastText

            objectName: "intentToastText"

            anchors.centerIn: parent
            width: Math.max(0, parent.width - 32)
            text: control.intentMessage
            color: control.primaryTextColor
            font.pixelSize: Theme.fontBody
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
        }
    }

    Rectangle {
        id: intentQueuePanel

        objectName: "intentQueuePanel"
        readonly property var queued: control.queuedIntents || []

        visible: control.hasRunningIntent || queued.length > 0
        width: 286
        height: queueColumn.implicitHeight + 20
        radius: Theme.radiusLarge
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        anchors.right: parent.right

        Column {
            id: queueColumn

            spacing: 7
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                margins: 10
            }

            Text {
                visible: control.hasRunningIntent
                text: qsTr("处理中 · %1").arg(control.messageCatalog ? control.messageCatalog.intentKindText(control.runningIntent.kind, control.runningIntent.sourceCount) : "")
                color: control.primaryTextColor
                font.pixelSize: Theme.fontBody
                elide: Text.ElideRight
                width: parent.width
            }

            Row {
                visible: intentQueuePanel.queued.length > 0
                width: parent.width

                Text {
                    text: qsTr("%1 个请求排队中").arg(intentQueuePanel.queued.length)
                    color: control.mutedTextColor
                    font.pixelSize: Theme.fontSecondary
                    width: parent.width - cancelAllButton.width
                    anchors.verticalCenter: parent.verticalCenter
                }

                VcsToolButton {
                    id: cancelAllButton

                    objectName: "cancelAllQueuedButton"
                    text: qsTr("全部取消")
                    implicitWidth: 74
                    implicitHeight: Theme.hitAreaMinimum
                    labelPixelSize: Theme.fontSecondary
                    onClicked: control.cancelAllQueuedRequested()
                }
            }

            Repeater {
                model: intentQueuePanel.queued

                delegate: Row {
                    id: queuedIntentRow

                    required property var modelData
                    required property int index
                    width: queueColumn.width

                    Text {
                        text: control.messageCatalog ? control.messageCatalog.intentKindText(queuedIntentRow.modelData.kind, queuedIntentRow.modelData.sourceCount) : ""
                        color: control.primaryTextColor
                        font.pixelSize: Theme.fontSecondary
                        elide: Text.ElideRight
                        width: parent.width - cancelQueuedButton.width
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    VcsToolButton {
                        id: cancelQueuedButton

                        objectName: "cancelQueuedButton-" + queuedIntentRow.index

                        text: qsTr("取消")
                        implicitWidth: 58
                        implicitHeight: Theme.hitAreaMinimum
                        labelPixelSize: Theme.fontSecondary
                        onClicked: control.cancelQueuedRequested(Number(queuedIntentRow.modelData.id))
                    }
                }
            }
        }
    }

    Rectangle {
        id: imageOpenProgress

        objectName: "imageOpenProgress"
        // Opening a file is progress, not a failure, so this notice stays neutral.
        visible: control.opening
        width: progressRow.implicitWidth + 28
        height: 42
        radius: Theme.radiusLarge
        color: Theme.oscGlass
        border.color: Theme.oscBorder
        anchors.right: parent.right

        Row {
            id: progressRow

            spacing: 10
            anchors.centerIn: parent

            BusyIndicator {
                running: imageOpenProgress.visible
                width: 22
                height: 22
            }
            Text {
                text: control.openingText
                color: control.primaryTextColor
                font.pixelSize: Theme.fontBody
                anchors.verticalCenter: parent.verticalCenter
            }
            ReviewActionButton {
                objectName: "cancelImageOpenButton"
                text: qsTr("取消")
                implicitWidth: 58
                implicitHeight: Theme.hitAreaMinimum
                leftPadding: 8
                rightPadding: 8
                onClicked: control.cancelOpenRequested()
            }
        }
    }

    // A failed open is a real failure, so this is the one notice drawn in the error family.
    // The notice names itself (openFailureNotice), so this instance must not shadow it.
    OpenFailureNotice {
        message: control.openFailureMessage
        maxWidth: control.noticeWidth
        anchors.right: parent.right
        onDismissed: control.dismissOpenFailureRequested()
    }
}
