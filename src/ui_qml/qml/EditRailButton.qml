pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// Rail button for the 64 px edit tool rail (workspace redesign §7): a compact vertical tool
// selector - transparent at rest, the shared active ground while checked, so tool selection
// reads as the same language as a selected mode, one column beside the working copy.
// Extracted from ImageWorkspace.qml (CQ-01b slice 4); the component body never referenced the
// workspace, only its instances do.
Button {
    id: railButton

    property string helpText: ""
    // Same mirror contract as ReviewActionButton: Qt flips `checked` itself before
    // onClicked, so undo the flip and leave the caller's binding in charge.
    property bool mirrorsState: false

    implicitWidth: 56
    implicitHeight: 40
    padding: 2
    activeFocusOnTab: true
    hoverEnabled: true
    Accessible.description: helpText

    onToggled: {
        if (railButton.mirrorsState)
            railButton.toggle();
    }

    background: Rectangle {
        radius: Theme.radiusSubtle
        color: {
            if (railButton.checked)
                return Theme.controlChecked;
            if (!railButton.enabled)
                return "transparent";
            if (railButton.down)
                return Theme.fluentPressed;
            return railButton.hovered ? Theme.fluentHover : "transparent";
        }
        border.width: railButton.visualFocus ? 2 : 0
        border.color: Theme.focus

        // Local Motion instance (see InspectorTabButton): no cross-scope id resolution.
        Motion {
            id: motion
        }

        Behavior on color {
            ColorAnimation {
                easing.type: motion.settle
                duration: motion.duration(Theme.animationBase)
            }
        }
    }

    contentItem: Text {
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        text: railButton.text
        // Checked wins over disabled: the active tool must stay readable while busy.
        color: railButton.checked ? Theme.primaryText : (!railButton.enabled ? Theme.disabledText : Theme.primaryText)
        font.pixelSize: Theme.fontSecondary
        font.weight: railButton.checked ? Font.DemiBold : Font.Normal
        elide: Text.ElideRight
    }

    VcsToolTip {
        visible: railButton.hovered && railButton.helpText.length > 0
        text: railButton.helpText
    }
}
