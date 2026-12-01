pragma ComponentBehavior: Bound

import QtQuick
import "."

// The always-visible way back out of presentation mode: with the chrome hidden (H) every menu and
// bar disappears and the immersive HUD fades after 800 ms, so this persistent capsule names the H
// shortcut and restores the interface when clicked. The shell owns placement and the chrome state;
// the capsule owns its own look and reports the tap.
Rectangle {
    id: control

    // True while the chrome is hidden - the one condition that makes the capsule necessary.
    required property bool active
    // The shell's live text colour: the capsule sits on the glass overlay, not on the panel theme.
    property color primaryTextColor: Theme.primaryText

    signal restoreRequested

    objectName: "chromeRestorePill"
    visible: control.active
    z: 980
    height: 32
    // The capsule wraps its text: without an explicit width a Rectangle stays 0 px wide, so the
    // glass background and border paint nothing and the centred text floats at the window's top
    // edge with no pill behind it.
    width: restoreRow.implicitWidth + Theme.spaceSection * 2
    radius: 16
    color: restorePillHover.hovered ? Theme.oscGlassHover : Theme.oscGlass
    border.color: Theme.oscBorder
    border.width: 1
    opacity: restorePillHover.hovered ? 1.0 : 0.62

    Motion {
        id: motion
    }

    Behavior on opacity {
        NumberAnimation {
            easing.type: motion.settle
            duration: motion.duration(Theme.animationFast)
        }
    }

    HoverHandler {
        id: restorePillHover
    }

    TapHandler {
        onTapped: control.restoreRequested()
    }

    Row {
        id: restoreRow

        spacing: 7
        anchors.centerIn: parent

        Text {
            text: "↑"
            color: control.primaryTextColor
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            objectName: "chromeRestorePillText"

            text: qsTr("界面已隐藏 · 按 H 或点击恢复")
            color: control.primaryTextColor
            font.pixelSize: Theme.fontSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
