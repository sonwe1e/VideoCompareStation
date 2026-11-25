pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "VcsTheme.js" as Theme
import "FocusRing.js" as FocusRing

// Popup shell for the M-key issue capture: the observation is already frozen when this opens
// (the record was captured at the keypress), so typing takes as long as it takes. Enter
// attaches the typed note to that record, Escape attaches an empty one (the note is optional,
// never a gate). Focus lands in the field so the user can type immediately.
Popup {
    id: control

    signal accepted(string note)

    objectName: "issueNoteDialog"
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    popupType: Popup.Item
    modal: true
    dim: true
    focus: true
    padding: 0
    width: Math.min(460, (parent ? parent.width : 800) - 48)
    // Escape must record without a note rather than dismiss, so it is handled in the field;
    // outside-click dismissals are ignored to keep the capture explicit.
    closePolicy: Popup.NoAutoClose

    function save() {
        const note = noteField.text;
        control.accepted(note);
        control.close();
    }

    // Escape is "skip the note", not "cancel the capture": the issue is still recorded, just
    // without a note. Clearing first keeps save() on a single path.
    function saveEmpty() {
        noteField.clear();
        save();
    }

    onOpened: {
        noteField.clear();
        noteField.forceActiveFocus();
    }

    Overlay.modal: Rectangle {
        color: Theme.modalScrim
    }

    background: Rectangle {
        color: Theme.menu
        radius: Theme.radiusCard
        border.width: 1
        border.color: Theme.menuBorder
    }

    contentItem: Column {
        spacing: 14
        padding: 22

        Label {
            text: qsTr("记录当前问题")
            color: Theme.primaryText
            font.pixelSize: Theme.fontGroupTitle
            font.weight: Font.DemiBold
        }
        Label {
            width: parent.width - parent.padding * 2
            text: qsTr("备注可留空。回车保存，Esc 直接记录。")
            color: Theme.secondaryText
            font.pixelSize: Theme.fontSecondary
            wrapMode: Text.Wrap
        }
        TextField {
            id: noteField

            objectName: "issueNoteField"
            width: parent.width - parent.padding * 2
            placeholderText: qsTr("备注（可选）")
            color: Theme.primaryText
            placeholderTextColor: Theme.disabledText
            selectionColor: Theme.accent
            selectedTextColor: Theme.inverseText
            font.pixelSize: Theme.fontCompact
            background: Rectangle {
                radius: Theme.radiusSmall
                color: Theme.panel
                // DS-01/DS-02: the U12 keyboard-only ring through the shared predicate, at
                // the global 2 px Theme.focus standard (this field used its own 1 px accent).
                border.width: FocusRing.keyboardFocusRing(noteField) ? 2 : 1
                border.color: FocusRing.keyboardFocusRing(noteField) ? Theme.focus : Theme.controlBorder
            }
            onAccepted: control.save()
            Keys.onEscapePressed: control.saveEmpty()
        }
        Row {
            spacing: Theme.spaceMain
            layoutDirection: Qt.RightToLeft

            anchors {
                right: parent.right
                rightMargin: parent.padding
            }

            // Dialog-family footer buttons (same metrics as ClipExportDialog): text-sized
            // ReviewActionButtons with the primary action rightmost. The previous icon-sized
            // VcsToolButtons were 34 px wide, so the four-character secondary label elided.
            ReviewActionButton {
                objectName: "issueNoteSaveButton"
                text: qsTr("记录")
                prominent: true
                implicitWidth: 80
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                onClicked: control.save()
            }
            ReviewActionButton {
                text: qsTr("留空记录")
                implicitWidth: 104
                implicitHeight: 30
                leftPadding: 12
                rightPadding: 12
                onClicked: control.saveEmpty()
            }
        }
    }
}
