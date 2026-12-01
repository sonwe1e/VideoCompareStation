pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."
import "FocusRing.js" as FocusRing

// Fade blend parameter band for the image comparison stage: three snap points, a percentage
// readout and the A/B ratio slider. The workspace only decides when the band is visible; the
// band owns its keyboard contract (Tab stops, Space/Enter activation on the chips, arrows on
// the slider) and its accessible roles. Extracted from ImageWorkspace.qml (CQ-01b slice 2) so
// the band can be reasoned about without the multi-thousand-line workspace.
Row {
    id: control

    required property var imageReview
    // The band's single source of truth. The stage overlay mirrors the same controller value;
    // reading it here keeps the readout, the selection state and the slider in step even when
    // the overlay is not instantiated.
    readonly property real fraction: control.imageReview ? Number(control.imageReview.fadePosition) : 0

    spacing: 10

    WheelHandler {
        objectName: "imageFadeWheelHandler"
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onWheel: event => {
            if (!control.imageReview)
                return;
            const step = event.angleDelta.y / 120 * 0.05;
            const next = Math.max(0, Math.min(1, Number(control.imageReview.fadePosition) + step));
            control.imageReview.fadePosition = next;
            event.accepted = true;
        }
    }

    FadeSnapChip {
        chipObjectName: "imageFadeSnap0"
        chipLabel: qsTr("全A")
        fraction: 0
        onActivated: {
            if (control.imageReview)
                control.imageReview.fadePosition = 0;
        }
    }
    FadeSnapChip {
        chipObjectName: "imageFadeSnap50"
        chipLabel: "50%"
        fraction: 0.5
        onActivated: {
            if (control.imageReview)
                control.imageReview.fadePosition = 0.5;
        }
    }
    FadeSnapChip {
        chipObjectName: "imageFadeSnap100"
        chipLabel: qsTr("全B")
        fraction: 1
        onActivated: {
            if (control.imageReview)
                control.imageReview.fadePosition = 1;
        }
    }

    Text {
        // Fixed width: a readout that resizes with its own digits would make the whole
        // chip jitter under the cursor while the slider is being dragged.
        objectName: "imageFadeRatioText"
        width: 156
        height: 30
        verticalAlignment: Text.AlignVCenter
        text: {
            const fractionB = control.fraction;
            const percentB = Math.round(fractionB * 100);
            if (percentB === 0 && fractionB > 0)
                return qsTr("淡化 · A >99% / B <1%");
            if (percentB === 100 && fractionB < 1)
                return qsTr("淡化 · A <1% / B >99%");
            return qsTr("淡化 · A %1% / B %2%").arg(100 - percentB).arg(percentB);
        }
        color: Theme.mutedText
        font.pixelSize: Theme.fontSecondary
    }
    Slider {
        id: imageFadeSlider

        objectName: "imageFadeSlider"
        width: 170
        height: 30
        from: 0
        to: 1
        // Same 5 % step the wheel uses; QQuickSlider maps arrows to stepSize and
        // PageUp/PageDown to ten steps, and moved() carries both to the controller.
        stepSize: 0.05
        activeFocusOnTab: true
        Accessible.role: Accessible.Slider
        Accessible.name: qsTr("淡化比例")
        Accessible.focusable: true
        Accessible.description: {
            const percentB = Math.round(control.fraction * 100);
            return qsTr("A %1% / B %2%").arg(100 - percentB).arg(percentB);
        }
        value: control.imageReview ? control.imageReview.fadePosition : 0.5
        padding: 6
        onMoved: {
            if (control.imageReview)
                control.imageReview.fadePosition = value;
        }

        background: Rectangle {
            x: imageFadeSlider.leftPadding + (imageFadeSlider.horizontal ? 0 : (imageFadeSlider.availableWidth - width) / 2)
            y: imageFadeSlider.topPadding + (imageFadeSlider.horizontal ? (imageFadeSlider.availableHeight - height) / 2 : 0)
            width: imageFadeSlider.horizontal ? imageFadeSlider.availableWidth : implicitWidth
            height: imageFadeSlider.horizontal ? implicitHeight : imageFadeSlider.availableHeight
            implicitWidth: 200
            implicitHeight: 6
            radius: Theme.radiusTag
            color: Theme.menuBorder

            Rectangle {
                y: imageFadeSlider.horizontal ? 0 : imageFadeSlider.visualPosition * parent.height
                width: imageFadeSlider.horizontal ? imageFadeSlider.position * parent.width : 6
                height: imageFadeSlider.horizontal ? 6 : imageFadeSlider.visualPosition * parent.height
                radius: Theme.radiusTag
                color: Theme.accent
            }
        }

        handle: Rectangle {
            x: imageFadeSlider.leftPadding + imageFadeSlider.visualPosition * (imageFadeSlider.availableWidth - width)
            y: imageFadeSlider.topPadding + imageFadeSlider.availableHeight / 2 - height / 2
            implicitWidth: 14
            implicitHeight: 14
            radius: Theme.radiusOverlay
            color: imageFadeSlider.pressed ? Theme.accent : Theme.primaryText
            border.width: FocusRing.keyboardFocusRing(imageFadeSlider) ? 2 : 1
            border.color: FocusRing.keyboardFocusRing(imageFadeSlider) ? Theme.focus : Theme.border
        }
    }

    // Fade blend snap point (全A / 50 % / 全B). A bare Rectangle cannot be reached by Tab, so
    // the three chips carry the same focus contract as the wipe handle: a tab stop, keyboard
    // activation (Space / Enter / keypad Enter), an accessible button, and the U12
    // keyboard-only ring. `fraction` is the snap position the chip represents.
    component FadeSnapChip: Rectangle {
        id: chip

        required property string chipLabel
        required property real fraction
        required property string chipObjectName
        // The endpoints are exact: 99.9 % still reads as a blend (the readout says ">99 %"),
        // so only a true 0/1 lights 全A/全B. The middle point keeps the 0.1 % snap tolerance.
        readonly property bool selected: {
            if (!control.imageReview)
                return false;
            const position = Number(control.imageReview.fadePosition);
            if (chip.fraction === 0 || chip.fraction === 1)
                return position === chip.fraction;
            return Math.abs(position - chip.fraction) <= 0.001;
        }

        signal activated

        objectName: chip.chipObjectName
        width: 36
        height: Theme.hitAreaMinimum
        radius: Theme.radiusMicro
        activeFocusOnTab: true
        Accessible.role: Accessible.Button
        Accessible.name: chip.chipLabel
        Accessible.focusable: true
        Accessible.onPressAction: chip.activated()
        color: pointer.pressed ? Theme.fluentPressed : (chip.selected ? Theme.controlChecked : (pointer.containsMouse ? Theme.fluentHover : "transparent"))
        // A bare Item has no visualFocus and the chip's pointer area never takes focus, so
        // activeFocus can only arrive through Tab/Backtab - the documented honest-ring case.
        border.width: chip.activeFocus ? 2 : 1
        border.color: chip.activeFocus ? Theme.focus : (pointer.containsMouse ? Theme.borderHover : Theme.controlBorder)

        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                event.accepted = true;
                chip.activated();
            }
        }

        Text {
            anchors.centerIn: parent
            text: chip.chipLabel
            color: Theme.secondaryText
            font.pixelSize: Theme.fontCaption
        }

        MouseArea {
            id: pointer

            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: chip.activated()
        }
    }
}
