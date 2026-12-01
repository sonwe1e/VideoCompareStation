pragma ComponentBehavior: Bound

import QtQuick
import "."

// The floating probe overlay drawn over a displayed image: two hairlines, the center pip and
// the coordinate card. The workspace owns the probe state and the sample math; this component
// only draws it, so it can be reused for the wipe and fade surfaces without reaching back into
// ImageWorkspace.
Item {
    id: crosshair

    required property Image imageItem
    required property string key
    property var hoverPoint
    property bool verbose: false
    // (sourceSlot) -> {r, g, b, a, alphaPercent} or null; the sample for the card's swatch.
    property var sampleForSlot
    // (sourceSlot, sample) -> string; the card's per-side label.
    property var cardLabelForSlot
    // (value) -> string; the integer/float channel formatting shared with the status bar.
    property var channelText

    anchors.fill: parent
    visible: Boolean(crosshair.hoverPoint && imageItem.status === Image.Ready)
    z: 16

    readonly property real targetX: crosshair.hoverPoint ? imageItem.x + crosshair.hoverPoint.normX * imageItem.width : 0
    readonly property real targetY: crosshair.hoverPoint ? imageItem.y + crosshair.hoverPoint.normY * imageItem.height : 0
    readonly property real imageLeft: Math.max(0, imageItem.x)
    readonly property real imageTop: Math.max(0, imageItem.y)
    readonly property real imageRight: Math.min(width, imageItem.x + imageItem.width)
    readonly property real imageBottom: Math.min(height, imageItem.y + imageItem.height)
    readonly property var cardSample: crosshair.sampleForSlot ? crosshair.sampleForSlot(crosshair.hoverPoint ? crosshair.hoverPoint.sourceSlot : 2) : null

    // Vertical hairline
    Rectangle {
        objectName: "imageCrosshairVertical-" + crosshair.key
        x: Math.round(crosshair.targetX)
        y: crosshair.imageTop
        width: 1
        height: Math.max(0, crosshair.imageBottom - crosshair.imageTop)
        color: Theme.probeLineMuted

        Rectangle {
            x: -1
            width: parent.width + 2
            height: parent.height
            z: -1
            color: Theme.probeHalo
        }
    }

    // Horizontal hairline
    Rectangle {
        objectName: "imageCrosshairHorizontal-" + crosshair.key
        x: crosshair.imageLeft
        y: Math.round(crosshair.targetY)
        width: Math.max(0, crosshair.imageRight - crosshair.imageLeft)
        height: 1
        color: Theme.probeLineMuted

        Rectangle {
            y: -1
            width: parent.width
            height: parent.height + 2
            z: -1
            color: Theme.probeHalo
        }
    }

    // Center pip at the probe point
    Rectangle {
        x: Math.round(crosshair.targetX - 2)
        y: Math.round(crosshair.targetY - 2)
        width: 4
        height: 4
        radius: Theme.radiusNano
        color: Theme.probePip
    }

    // Coordinate card: concise "(x, y)", or detailed original-pixel readout (P).
    Rectangle {
        objectName: "imageCrosshairCoordinates-" + crosshair.key
        x: Math.min(crosshair.width - width - 8, Math.max(8, Math.round(crosshair.targetX + 12)))
        y: Math.min(crosshair.height - height - 8, Math.max(8, Math.round(crosshair.targetY + 12)))
        width: crosshairCardRow.implicitWidth + 10
        height: crosshair.verbose ? 24 : 18
        radius: Theme.radiusMicro
        color: Theme.oscGlass
        border.color: Theme.probe
        border.width: 1

        Row {
            id: crosshairCardRow

            spacing: Theme.spaceMicro
            anchors.centerIn: parent

            Rectangle {
                visible: crosshair.verbose && crosshair.cardSample !== null
                width: 14
                height: 14
                radius: Theme.radiusNano
                color: crosshair.cardSample ? Qt.rgba(crosshair.cardSample.r / 255, crosshair.cardSample.g / 255, crosshair.cardSample.b / 255, 1) : "transparent"
                border.width: 1
                border.color: Theme.probe
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                objectName: "imageCrosshairCoordinateText-" + crosshair.key
                text: {
                    if (!crosshair.hoverPoint)
                        return "";
                    const coords = "(%1, %2)".arg(crosshair.hoverPoint.imgX).arg(crosshair.hoverPoint.imgY);
                    if (!crosshair.verbose || !crosshair.cardSample)
                        return coords;
                    const s = crosshair.cardSample;
                    const hoverSlot = crosshair.hoverPoint.sourceSlot;
                    // The card follows the same integer/float switch as the status bar, so
                    // the two can never disagree about what a number means.
                    return "%1 · %2 · R %3 G %4 B %5 A %6 · α %7%".arg(crosshair.cardLabelForSlot(hoverSlot, s)).arg(coords).arg(crosshair.channelText(s.r)).arg(crosshair.channelText(s.g)).arg(crosshair.channelText(s.b)).arg(crosshair.channelText(s.a)).arg(s.alphaPercent);
                }
                color: Theme.probe
                font.pixelSize: Theme.fontCaption
                font.family: Theme.fontFamilyMono
                font.weight: Font.Bold
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }
}
