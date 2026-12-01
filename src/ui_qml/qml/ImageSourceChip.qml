pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// One side's identity chip in the image workspace header: the A/B badge, the file name, the
// direct-look activation, the per-side close menu and the drop-to-replace surface. The
// workspace owns the session state; this component draws one side and reports intents through
// its signals, so neither side can drift onto the other's slot.
ReviewActionButton {
    id: sourceChip

    required property int sourceSlot
    required property real compactWidthLimit
    // The workspace surface this chip describes: the side flags, the mode and the functions
    // that resolve a title and validate a dropped URL.
    property bool hasPair
    property bool hasPrimary
    property bool hasSecondary
    property int compareMode
    property bool singleViewShowSecondary
    property bool compactChrome
    property bool editModeActive
    property string closeSideBlockedReason
    property var isImageFileUrl
    // The focus hand-back target lives on ReviewActionButton (`focusTarget`): re-declaring it
    // here shadowed the base property, so the base's after-click hand-back read its own null
    // value and the chip kept the keyboard. Space then re-fired the chip instead of toggling
    // A/B, which is the exact failure the hand-back exists to prevent.

    property string chipTitle: ""
    property string chipPath: ""
    // A screen-reader user has no hover and no drag: the chip has to say which side it is, which
    // file it shows, and that activating it takes the canvas to that source. The close menu is a
    // separate control and announces itself there.
    Accessible.role: Accessible.Button
    Accessible.name: qsTr("%1 源 · %2").arg(sourceChip.isSecondary ? qsTr("B") : qsTr("A")).arg(sourceChip.chipTitle.length > 0 ? sourceChip.chipTitle : qsTr("未载入"))
    Accessible.description: sourceChip.chipPath
    Accessible.onPressAction: sourceChip.directLookRequested()

    readonly property bool isSecondary: sourceSlot === 3
    readonly property real nameInset: leftPadding + rightPadding + sourceBadge.width + sourceChipLabel.spacing
    readonly property real naturalChipWidth: nameInset + Math.ceil(sourceName.implicitWidth)
    // The chip highlights itself while the stage shows exactly this side.
    readonly property bool isDisplayed: sourceChip.hasPair && sourceChip.compareMode === 0 && (isSecondary === sourceChip.singleViewShowSecondary)
    readonly property color sourceAccent: isSecondary ? Theme.sourceB : Theme.sourceA
    readonly property color sourceBorder: isSecondary ? Theme.sourceBBorder : Theme.sourceABorder
    readonly property bool dropHovered: chipDropArea.containsDrag

    signal directLookRequested
    signal replaceDropped(url url)
    // I0x "右键关闭此图片": the chip's right-click menu asks the workspace to close
    // exactly this side. The signal carries no index and no filename - the chip is the
    // side's own component, so the target can never drift to the other slot.
    signal closeRequested

    implicitHeight: 30
    implicitWidth: sourceChip.compactChrome ? Math.min(naturalChipWidth, compactWidthLimit) : Math.min(220, Math.max(120, sourceChipLabel.implicitWidth + 34))
    leftPadding: Theme.spaceMain
    rightPadding: Theme.spaceMain
    enabled: !sourceChip.editModeActive

    onClicked: directLookRequested()

    // Right-click on the filename label opens this side's close menu. The handler only
    // accepts the right button, so the left-button activation above (the direct look)
    // never fires first: no view switch, no A/B flip and no drag can happen before the
    // menu appears. It is also invisible to the chip's own Button handling, which only
    // reacts to the left button.
    TapHandler {
        id: chipContextHandler

        acceptedButtons: Qt.RightButton
        gesturePolicy: TapHandler.DragThreshold

        onTapped: function (eventPoint, button) {
            sourceChip.openCloseMenu(eventPoint.position);
        }
    }

    function openCloseMenu(position) {
        closeMenu.popup(sourceChip, position);
        return true;
    }

    contentItem: Row {
        id: sourceChipLabel

        spacing: Theme.spaceMicro
        leftPadding: 0

        Rectangle {
            id: sourceBadge

            width: 18
            height: 18
            radius: Theme.radiusMicro
            // The badge carries the slot's identity colour (dark source ground, source
            // letter); the card body stays neutral so a chip never reads as a second
            // task-tab language.
            color: sourceChip.isDisplayed ? sourceChip.sourceAccent : (sourceChip.isSecondary ? Theme.sourceBBackground : Theme.sourceABackground)
            anchors.verticalCenter: parent.verticalCenter

            Text {
                anchors.centerIn: parent
                text: sourceChip.isSecondary ? "B" : "A"
                color: sourceChip.isDisplayed ? Theme.sourceInk : sourceChip.sourceAccent
                font.pixelSize: Theme.fontSecondary
                font.weight: Font.Bold
            }
        }

        Text {
            id: sourceName

            text: sourceChip.chipTitle
            color: sourceChip.enabled ? (sourceChip.isDisplayed ? Theme.primaryText : Theme.secondaryText) : Theme.disabledText
            font.pixelSize: Theme.fontSecondary
            elide: Text.ElideMiddle
            width: Math.min(implicitWidth, sourceChip.compactChrome ? Math.max(0, sourceChip.width - sourceChip.nameInset) : 150)
            anchors.verticalCenter: parent.verticalCenter

            HoverHandler {
                id: chipTitleHover
            }

            VcsToolTip {
                visible: chipTitleHover.hovered && sourceChip.chipPath.length > 0
                text: sourceChip.chipPath
            }
        }
    }

    background: Rectangle {
        radius: Theme.radiusSubtle
        color: {
            if (!sourceChip.enabled)
                return "transparent";
            // The side the canvas is showing reuses the quiet active ground the mode
            // chips use; the resting card is a neutral file row, never a dyed pill.
            if (sourceChip.isDisplayed)
                return Theme.controlChecked;
            if (sourceChip.down)
                return Theme.fluentPressed;
            if (sourceChip.hovered)
                return Theme.fluentHover;
            return Theme.raisedPanel;
        }
        border.width: 1
        border.color: sourceChip.hovered && !sourceChip.isDisplayed ? Theme.controlBorder : "transparent"
    }

    // One still image replaces this side. Multi-URL and non-image drags are rejected so
    // they keep the workspace-level open/append drop semantics.
    DropArea {
        id: chipDropArea

        objectName: (sourceChip.isSecondary ? "imageSourceChipDropAreaB" : "imageSourceChipDropAreaA")
        anchors.fill: parent
        onEntered: drag => {
            if (!drag.hasUrls || drag.urls.length !== 1 || !sourceChip.isImageFileUrl(drag.urls[0]))
                drag.accepted = false;
        }
        onDropped: drop => {
            drop.acceptProposedAction();
            sourceChip.replaceDropped(drop.urls[0]);
        }
    }

    // I0x: this side's close menu. The same VcsMenu component the rest of the shell
    // uses, so the popup, focus and keyboard behaviour stay one contract. Every row is
    // addressed through the chip that owns the side, never through a display position.
    VcsMenu {
        id: closeMenu

        objectName: (sourceChip.isSecondary ? "imageSourceChipCloseMenuB" : "imageSourceChipCloseMenuA")
        // Closing is only meaningful while this side actually holds an image.
        enabled: sourceChip.isSecondary ? sourceChip.hasSecondary : sourceChip.hasPrimary

        onClosed: {
            // The menu took the keyboard while it was open; hand it back to the
            // workspace so Space/T and the other review shortcuts work immediately.
            Qt.callLater(() => {
                if (sourceChip.focusTarget)
                    sourceChip.focusTarget.forceActiveFocus();
            });
        }

        VcsMenuItem {
            objectName: (sourceChip.isSecondary ? "imageCloseSecondaryAction" : "imageClosePrimaryAction")
            text: sourceChip.isSecondary ? qsTr("关闭此图片（B）") : qsTr("关闭此图片（A）")
            enabled: closeMenu.enabled
            onTriggered: {
                closeMenu.close();
                sourceChip.closeRequested();
            }
        }
        VcsMenuItem {
            objectName: (sourceChip.isSecondary ? "imageCloseSecondaryReason" : "imageClosePrimaryReason")
            // Never leave the user without a reason: an edit session with unsaved
            // changes refuses the close instead of dropping the work silently.
            visible: sourceChip.closeSideBlockedReason.length > 0
            enabled: false
            text: sourceChip.closeSideBlockedReason
            contentItem: Text {
                text: sourceChip.closeSideBlockedReason
                wrapMode: Text.Wrap
                color: Theme.mutedText
                font.pixelSize: Theme.fontSecondary
                verticalAlignment: Text.AlignVCenter
            }
        }
    }

    Rectangle {
        objectName: (sourceChip.isSecondary ? "imageSourceChipDropHintB" : "imageSourceChipDropHintA")
        visible: sourceChip.dropHovered
        anchors.fill: parent
        radius: Theme.radiusLarge
        color: Theme.dropScrim
        border.color: sourceChip.sourceBorder
        border.width: 2

        Text {
            anchors.centerIn: parent
            text: qsTr("松开替换 %1").arg(sourceChip.isSecondary ? "B" : "A")
            color: Theme.primaryText
            font.pixelSize: Theme.fontSecondary
            font.weight: Font.DemiBold
        }
    }
}
