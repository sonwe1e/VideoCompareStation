import QtQuick
import QtTest
import QtQuick.Controls
import "../../../../src/ui_qml/qml/FocusRing.js" as FocusRing

// DS-01: the U12 keyboard-only focus ring, as one shared predicate. The point of this suite
// is that the rule is identical on every Control family the product uses - a plain text
// field, an editable SpinBox (focus forwarded to the editor), a Button and a Slider - and
// that a mouse press never lights the ring while Tab, Backtab and the Shortcut reason do.
// The FocusReason constants inside the module are pinned here against the real Qt enum, so
// a wrong constant fails this suite instead of silently dimming a ring in the product.
Item {
    id: root

    width: 480
    height: 320

    // The module under test, imported the same way the product imports it.
    readonly property var ring: FocusRing

    // Focus probes on both sides of the field: the ring cases drive REAL Tab / Backtab key
    // events through the window (the same method tst_review_offset_spin_box.qml uses),
    // because a synthetic forceActiveFocus(reason) does not light visualFocus in a test
    // window - only the platform focus navigation does.
    Item {
        id: probeBefore

        objectName: "probeBefore"
        x: 20
        y: 20
        width: 10
        height: 10
        focus: true
    }

    TextField {
        id: plainField

        objectName: "plainField"
        x: 20
        y: 40
        width: 200
        text: "note"
    }

    SpinBox {
        id: editableBox

        objectName: "editableBox"
        x: 20
        y: 70
        width: 160
        editable: true
        value: 3
        from: 0
        to: 9
    }

    Button {
        id: plainButton

        objectName: "plainButton"
        x: 20
        y: 120
        text: "Press"
    }

    Slider {
        id: plainSlider

        objectName: "plainSlider"
        x: 20
        y: 170
        width: 200
        value: 0.5
    }

    TestCase {
        name: "FocusRing"
        when: windowShown

        function init() {
            probeBefore.forceActiveFocus();
            wait(0);
        }

        function test_null_item_is_not_focused() {
            compare(ring.keyboardFocusRing(null), false, "no item, no ring");
            compare(ring.keyboardFocusRing(undefined), false);
        }

        // The constants inside the module are Qt::FocusReason values; this pins them against
        // the real enum so a typo cannot turn every ring off.
        function test_focus_reason_constants_match_the_qt_enum() {
            const reasons = ring.focusReasons();
            compare(reasons.tab, Qt.TabFocusReason);
            compare(reasons.backtab, Qt.BacktabFocusReason);
            compare(reasons.shortcut, Qt.ShortcutFocusReason);
            // The two reasons that must never light a ring.
            verify(Qt.MouseFocusReason !== reasons.tab && Qt.MouseFocusReason !== reasons.backtab
                   && Qt.MouseFocusReason !== reasons.shortcut);
            verify(Qt.PopupFocusReason !== reasons.tab && Qt.PopupFocusReason !== reasons.backtab
                   && Qt.PopupFocusReason !== reasons.shortcut);
        }

        // Real Tab in from the left probe lights the ring; real Backtab out clears it. The
        // keyboard path uses platform focus navigation, not a synthetic focus reason.
        function test_real_tab_and_backtab_drive_the_ring() {
            probeBefore.forceActiveFocus();
            keyClick(Qt.Key_Tab);
            tryVerify(() => plainField.activeFocus);
            tryVerify(() => ring.keyboardFocusRing(plainField), 5000, "Tab must light the ring");

            keyClick(Qt.Key_Tab);
            tryVerify(() => !plainField.activeFocus);
            verify(!ring.keyboardFocusRing(plainField), "losing focus clears the ring");

            // Backtab from the spin box lands on the field (the spin box is the next
            // tab stop after it); from the button it would stop at the spin box first.
            editableBox.forceActiveFocus();
            keyClick(Qt.Key_Backtab);
            tryVerify(() => plainField.activeFocus);
            tryVerify(() => ring.keyboardFocusRing(plainField), 5000,
                      "Backtab must light the ring too");
        }

        // The DS-01 defect this replaces: a mouse click used to leave the ring behind.
        function test_mouse_click_leaves_no_ring_on_any_control() {
            mouseClick(plainField, plainField.width / 2, plainField.height / 2);
            verify(plainField.activeFocus, "the click did focus the field");
            verify(!plainField.visualFocus, "a mouse focus is not a visual focus");
            verify(!ring.keyboardFocusRing(plainField));

            mouseClick(plainButton, plainButton.width / 2, plainButton.height / 2);
            verify(plainButton.activeFocus);
            verify(!ring.keyboardFocusRing(plainButton), "a clicked button keeps no ring");

            mouseClick(plainSlider, plainSlider.width / 2, plainSlider.height / 2);
            verify(plainSlider.activeFocus);
            verify(!ring.keyboardFocusRing(plainSlider));
        }

        // The EdgeField case: an editable SpinBox forwards focus to its editor, where the
        // control's own visualFocus reads false. A bare visualFocus ring never lit here -
        // this is the exact defect DS-01 fixed on the crop dialogs' EdgeField.
        function test_editable_spin_box_ring_follows_the_editor() {
            plainField.forceActiveFocus();
            keyClick(Qt.Key_Tab);
            tryVerify(() => editableBox.contentItem.activeFocus, 5000,
                      "the editor holds the focus");
            // The contract is behavioural: keyboard focus lights the ring even though the
            // focus rests on the editor rather than the control (a bare visualFocus ring
            // would miss it). Whether the control's own visualFocus reads true or false
            // here is a Qt internal this suite does not pin.
            verify(ring.keyboardFocusRing(editableBox),
                   "the keyboard ring must still light through the editor");

            // A mouse click into the editor must not light it.
            plainField.forceActiveFocus();
            mouseClick(editableBox.contentItem, editableBox.contentItem.width / 2,
                       editableBox.contentItem.height / 2);
            tryVerify(() => editableBox.contentItem.activeFocus);
            verify(!ring.keyboardFocusRing(editableBox),
                   "a mouse focus into the editor lights no ring");
        }
    }
}
