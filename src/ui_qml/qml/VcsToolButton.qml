pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Effects
import "VcsTheme.js" as Theme

ToolButton {
    id: control

    property string helpText: ""
    property url iconSource: ""
    property int iconExtent: 20
    property int labelPixelSize: Theme.fontGroupTitle
    property real controlRadius: Theme.radiusMedium
    property bool prominent: false
    property int toolTipDelay: Theme.toolTipDelay

    implicitWidth: 34
    implicitHeight: 34
    padding: 0
    // Tool buttons sit on toolbars and the player OSC, so they rest without a fill and only
    // show a surface on hover; the prominent variant is the one filled action in its group.
    flat: true
    activeFocusOnTab: true
    hoverEnabled: true
    Accessible.name: helpText.length > 0 ? helpText.split("\n")[0] : text
    Accessible.description: helpText

    // DS-06: the icon's colour is not baked into the asset. The SVGs under assets/icons
    // are monochrome silhouettes (no fill attribute), and MultiEffect's colorization paints
    // them with the same colour the text fallback below uses - so an icon button and a text
    // button in the same toolbar read with one colour in every state, including disabled,
    // where a faded icon used to sink to ~2.5:1 while the neighbouring label stayed at
    // ~5.4:1. A theme change is now one token, not ten asset files.
    readonly property color iconTintColor: control.checked ? Theme.primaryText : (!control.enabled ? Theme.disabledText : (control.prominent ? Theme.inverseText : Theme.primaryText))

    contentItem: Item {
        Image {
            id: iconImage

            anchors.centerIn: parent
            visible: control.iconSource.toString().length > 0
            source: control.iconSource
            sourceSize.width: control.iconExtent
            sourceSize.height: control.iconExtent
            fillMode: Image.PreserveAspectFit
            // The silhouette itself is painted by the colorization below; the source image
            // stays transparent to the layout but must not paint its own (black) default.
            opacity: 0
            scale: control.down ? 0.9 : 1.0

            Motion {
                id: motion
            }

            Behavior on scale {
                NumberAnimation {
                    easing.type: motion.settle
                    duration: motion.duration(Theme.animationFast)
                }
            }
            Behavior on opacity {
                NumberAnimation {
                    easing.type: motion.settle
                    duration: motion.duration(Theme.animationBase)
                }
            }
            Behavior on scale {
                NumberAnimation {
                    easing.type: motion.settle
                    duration: motion.duration(Theme.animationBase)
                }
            }

            // DS-06: the tint itself. Colorization replaces every non-transparent pixel with
            // iconTintColor, which is what turns a monochrome silhouette into a themed icon.
            // Hidden while there is no icon so the effect costs nothing on text-only buttons.
            MultiEffect {
                anchors.fill: parent
                source: iconImage
                visible: control.iconSource.toString().length > 0
                // Qt 6's MultiEffect takes the colour effects as 0..1 strengths (there are
                // no *Enabled switches in this version), so only the two colourisation
                // properties are set: strength 1.0 replaces every non-transparent pixel with
                // the tint, which is exactly what a monochrome silhouette needs.
                colorization: 1.0
                colorizationColor: control.iconTintColor
            }
        }

        Text {
            anchors.fill: parent
            visible: control.iconSource.toString().length === 0
            text: control.text
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            // Checked wins over disabled: while busy disables the row, the active mode must
            // stay readable instead of collapsing into the disabled grey.
            color: control.checked ? Theme.primaryText : (!control.enabled ? Theme.disabledText : (control.prominent ? Theme.inverseText : Theme.primaryText))
            font.pixelSize: control.labelPixelSize
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }
    }

    background: Rectangle {
        radius: control.controlRadius
        color: {
            // Checked wins over disabled: while busy disables the row, the active mode must
            // stay readable instead of collapsing into the disabled grey.
            if (control.checked)
                return Theme.controlChecked;
            if (!control.enabled)
                return control.flat ? "transparent" : Theme.disabledPanel;
            if (control.prominent)
                return control.down ? Theme.accentPressed : (control.hovered ? Theme.accentHover : Theme.accentFill);
            if (control.flat)
                return control.down ? Theme.fluentPressed : (control.hovered ? Theme.fluentHover : "transparent");
            return control.down ? Theme.controlPressed : (control.hovered ? Theme.controlHover : Theme.control);
        }
        // Apple-style flat controls carry no resting outline: hover and press are a fill, and
        // the only line the user sees is the keyboard focus ring.
        border.width: control.visualFocus ? 2 : 0
        border.color: Theme.focus

        Behavior on color {
            ColorAnimation {
                easing.type: motion.settle
                duration: motion.duration(Theme.animationBase)
            }
        }
        Behavior on border.color {
            ColorAnimation {
                easing.type: motion.settle
                duration: motion.duration(Theme.animationFast)
            }
        }
    }

    VcsToolTip {
        visible: control.hovered && control.helpText.length > 0
        text: control.helpText
        delay: control.toolTipDelay
    }
}
