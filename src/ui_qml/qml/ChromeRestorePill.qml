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

    // One sentence, two consumers: the visible label and what a screen reader announces. Keeping
    // them one property means a wording change cannot leave the announcement behind.
    readonly property string labelText: qsTr("界面已隐藏 · 按 H 或点击恢复")

    objectName: "chromeRestorePill"
    // The capsule is the only way back that stays on screen in presentation mode, so a
    // screen-reader user has to hear it. A pointer press is not the only way in: the press action
    // is how assistive technology activates it, and H stays the keyboard path.
    Accessible.role: Accessible.Button
    Accessible.name: control.labelText
    Accessible.description: qsTr("恢复菜单、工具栏与检查器")
    Accessible.onPressAction: control.restoreRequested()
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

            text: control.labelText
            color: control.primaryTextColor
            font.pixelSize: Theme.fontSecondary
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
