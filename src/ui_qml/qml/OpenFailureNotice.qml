import QtQuick
import "VcsTheme.js" as Theme

// The single place a refused open explains itself. It lives in its own component so a QML test can
// instantiate it directly and read the accessibility metadata: a failure notice that is only a
// coloured panel and a string is invisible to a screen reader, and a refused open is exactly the
// moment the user needs to be told why.
Rectangle {
    id: control

    // The reason text. Empty hides the notice.
    property string message: ""

    signal dismissed

    readonly property bool noticeVisible: message.length > 0

    visible: noticeVisible
    objectName: "openFailureNotice"
    radius: Theme.radiusLarge
    color: Theme.errorPanel
    border.color: Theme.errorBorder
    height: label.implicitHeight + 26
    width: Math.max(0, Math.min(label.implicitWidth + 34, maxWidth))

    // The width the owner allows; the stage clamps it so the notice never covers a panel.
    property real maxWidth: 560

    Accessible.role: Accessible.StaticText
    Accessible.name: message

    Text {
        id: label

        width: control.width - 34
        text: control.message
        color: Theme.errorText
        font.pixelSize: Theme.fontBody
        wrapMode: Text.Wrap
        anchors.centerIn: parent
    }

    TapHandler {
        onTapped: control.dismissed()
    }
}
