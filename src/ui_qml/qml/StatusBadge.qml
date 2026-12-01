pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// Small status pill for the image stage hints row: a dot or glyph plus a label, optionally an
// action. Extracted from ImageWorkspace.qml (CQ-01b slice 3). The only workspace fact it needed
// was the compact tier, now an explicit property, so the component stands on its own.
Rectangle {
    id: badge

    property string text: ""
    property string glyph: ""
    property bool actionable: false
    property string actionObjectName: ""
    property string actionDescription: ""
    property alias labelItem: badgeLabel
    property color dotColor: Theme.mutedText
    property color glyphColor: Theme.mutedText
    property bool dotVisible: true
    // Hollow ring for "no reading yet". A filled dot is a claim; a ring is the absence of
    // one, so an unprobed/unapplied state stays distinguishable from an applied state at
    // 6 px without inventing a fourth hue next to the source-identity colours.
    property bool dotHollow: false
    // The host's compact tier. Passing it in keeps the badge from reaching back into the
    // workspace, which is what made the old inline component hard to move.
    property bool compactChrome: false

    signal activated

    // Measure the natural label rather than the capped Text width. Otherwise the
    // compact width feeds back into its own implicit width and cannot expand again.
    implicitWidth: 20 + (dotVisible && glyph.length === 0 ? 6 : (glyph.length > 0 ? badgeGlyph.implicitWidth : 0)) + ((dotVisible || glyph.length > 0) ? 6 : 0) + badgeLabel.implicitWidth
    // Compact tier caps the badge so the hints row stays one band (dot + elided label),
    // and an invisible badge collapses to zero - positioners reserve slots for invisible
    // children, and the reserved widths wrapped the row into a second line (S3 gate).
    width: badge.compactChrome ? (visible ? Math.min(implicitWidth, 100) : 0) : implicitWidth
    height: badge.compactChrome && !visible ? 0 : Theme.hitAreaMinimum
    radius: Theme.radiusSubtle
    color: badge.actionable ? Theme.control : "transparent"
    border.width: 0

    Button {
        id: badgeAction

        objectName: badge.actionObjectName
        property bool blocksGlobalMediaShortcuts: true
        visible: badge.actionable
        enabled: badge.actionable
        anchors.fill: parent
        activeFocusOnTab: true
        hoverEnabled: true
        Accessible.name: badge.text
        Accessible.description: badge.actionDescription
        onClicked: badge.activated()

        contentItem: Item {}
        background: Rectangle {
            radius: Theme.radiusSubtle
            color: badgeAction.down ? Theme.controlPressed : (badgeAction.hovered ? Theme.controlHover : "transparent")
            border.width: badgeAction.visualFocus ? 2 : 0
            border.color: Theme.focus
        }
    }

    Row {
        id: badgeContent

        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            visible: badge.dotVisible && badge.glyph.length === 0
            width: 6
            height: 6
            radius: Theme.radiusTag
            color: badge.dotHollow ? "transparent" : badge.dotColor
            border.width: badge.dotHollow ? 1 : 0
            border.color: badge.dotColor
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            id: badgeGlyph

            visible: badge.glyph.length > 0
            text: badge.glyph
            color: badge.glyphColor
            font.pixelSize: Theme.fontSecondary
            font.weight: Font.Bold
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            id: badgeLabel

            text: badge.text
            color: Theme.primaryText
            font.pixelSize: Theme.fontCaption
            anchors.verticalCenter: parent.verticalCenter
            // Compact tier: elide against the capped badge (the dot and paddings share
            // the width); the wide window keeps the natural label.
            elide: Text.ElideRight
            width: badge.compactChrome ? Math.max(0, badge.width - (badge.implicitWidth - implicitWidth)) : implicitWidth
        }
    }
}
