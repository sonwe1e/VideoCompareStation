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
    // The width must come from the text laid out without wrapping. Measuring the wrapped label
    // instead is circular - its implicit width depends on the width this binding sets - and it
    // produced a panel that ignored maxWidth.
    width: Math.max(0, Math.min(measure.implicitWidth + 34, Math.max(maxWidth, minimumWidth)))

    // The width the owner allows; the stage clamps it so the notice never covers a panel.
    property real maxWidth: 560

    // A refused open is the one message the user cannot afford to miss, so a stage narrow enough to
    // leave no room must not delete it: below this width the notice keeps its floor and may overlap
    // the panel instead. That exception is deliberate - a readable error beats a silent one.
    readonly property real minimumWidth: 200

    Accessible.role: Accessible.StaticText
    Accessible.name: message

    Text {
        id: measure

        visible: false
        text: control.message
        font.pixelSize: Theme.fontBody
        wrapMode: Text.NoWrap
    }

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
