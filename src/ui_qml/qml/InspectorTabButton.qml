pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// Inspector tab: a compact pill with the shared active ground, a 2 px keyboard-only ring and
// radio-button accessibility. Extracted from ImageWorkspace.qml (CQ-01b slice 3); the component
// never referenced the workspace, so it needed no plumbing.
Rectangle {
    id: inspectorTab

    property string tabText: ""
    property bool active: false
    signal activated

    implicitWidth: inspectorTabLabel.implicitWidth + 24
    implicitHeight: 30
    radius: Theme.radiusSubtle
    color: inspectorTab.active ? Theme.controlChecked : (inspectorTabMouse.pressed ? Theme.fluentPressed : (inspectorTabMouse.containsMouse ? Theme.fluentHover : "transparent"))

    // A local Motion instance: resolving the id from an enclosing scope works at
    // runtime but trips qmllint's unqualified-access gate, and it silently couples this
    // component to whatever happens to declare that id above it.
    Motion {
        id: motion
    }

    Behavior on color {
        ColorAnimation {
            easing.type: motion.settle
            duration: motion.duration(Theme.animationFast)
        }
    }

    Accessible.role: Accessible.RadioButton
    Accessible.name: inspectorTab.tabText
    Accessible.checkable: true
    Accessible.checked: inspectorTab.active
    activeFocusOnTab: true
    Accessible.focusable: true
    Accessible.onPressAction: inspectorTab.activated()

    Keys.onPressed: event => {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
            event.accepted = true;
            inspectorTab.activated();
        }
    }

    Rectangle {
        anchors {
            fill: parent
            margins: -2
        }
        radius: inspectorTab.radius + 2
        color: "transparent"
        border.width: 2
        border.color: Theme.focus
        visible: inspectorTab.activeFocus
    }

    Text {
        id: inspectorTabLabel

        anchors.centerIn: parent
        text: inspectorTab.tabText
        font.pixelSize: Theme.fontCaption
        font.weight: inspectorTab.active ? Font.DemiBold : Font.Normal
        color: inspectorTab.active ? Theme.primaryText : (inspectorTabMouse.containsMouse ? Theme.primaryText : Theme.mutedText)
    }

    MouseArea {
        id: inspectorTabMouse

        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: inspectorTab.activated()
    }

    ToolTip.visible: false
}
