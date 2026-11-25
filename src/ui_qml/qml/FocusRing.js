.pragma library

// U12 focus contract (VcsTheme.js:67-83): the keyboard focus ring lights for keyboard focus
// only - Tab, Backtab and the Shortcut reason - and a mouse click leaves no ring behind.
// `visualFocus` is the single source for an item that holds focus itself. An editable
// SpinBox forwards focus to its TextInput editor, where the Control's own visualFocus
// reads false (verified on Qt 6.11), so there the editor's activeFocus together with the
// Control's focusReason decides. ReviewOffsetSpinBox.qml carries the full rationale;
// this module is the same rule as one reusable predicate so the ring sites cannot drift
// apart again (DS-01). Custom-drawn items whose pointer area never takes focus keep using
// plain activeFocus - there it can only arrive through Tab, which is already honest.
//
// A `.pragma library` script cannot see the QML `Qt` object, so the three FocusReason
// values are named once here; tst_focus_ring.qml pins them against the real Qt enum with
// real focus events, so a wrong constant fails the suite instead of the product.
// Qt 6 qnamespace.h numbers FocusReason sequentially from 0: MouseFocusReason = 0,
// TabFocusReason = 1, BacktabFocusReason = 2, ActiveWindowFocusReason = 3,
// PopupFocusReason = 4, ShortcutFocusReason = 5, MenuBarFocusReason = 6,
// OtherFocusReason = 7, NoFocusReason = 8. tst_focus_ring.qml pins these against the real
// enum, so a wrong constant fails the suite instead of silently dimming every ring.
const kTabFocusReason = 1; // Qt.TabFocusReason
const kBacktabFocusReason = 2; // Qt.BacktabFocusReason
const kShortcutFocusReason = 5; // Qt.ShortcutFocusReason

// Exposed so tst_focus_ring.qml can pin these numbers against the real Qt enum.
function focusReasons() {
    return {
        "tab": kTabFocusReason,
        "backtab": kBacktabFocusReason,
        "shortcut": kShortcutFocusReason
    };
}

// True when the item should draw its keyboard focus ring. Three arrival paths, one rule:
//   - the item holds the focus itself with a keyboard reason (Buttons, text fields),
//   - an editor inside a Control holds it while the Control keeps the keyboard reason
//     (the editable SpinBox case, where the Control's own activeFocus reads false),
//   - visualFocus, when the type exposes it, is Qt's own keyboard-focus flag and wins.
// A mouse focus carries MouseFocusReason, so it never lights a ring on any path. Note that
// TextField does not expose visualFocus (it reads undefined), which is why the reason check
// leads rather than visualFocus alone.
function keyboardFocusRing(item) {
    if (!item)
        return false;
    if (item.visualFocus === true)
        return true;
    const reason = item.focusReason;
    if (reason !== kTabFocusReason && reason !== kBacktabFocusReason
            && reason !== kShortcutFocusReason) {
        return false;
    }
    if (item.activeFocus === true)
        return true;
    const editor = item.contentItem;
    return Boolean(editor) && editor.activeFocus === true;
}
