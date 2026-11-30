pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Window
import "."

// Dark popup menu with a fixed width, used both for the top-level File/Compare/Analyze/View
// menus and for their one-level nested submenus. Rows are rendered by VcsMenuItem; the nested
// menus are VcsMenu again so submenu popups inherit the same background.
Menu {
    id: control

    property bool popupInputContext: true
    // Menu inherits Popup.visible, so submenu availability must not bind that state. The
    // delegate reads these properties when it renders this Menu as a parent-menu row.
    property bool menuItemVisible: true
    property bool menuItemEnabled: true
    property color menuBackgroundColor: Theme.menu
    property color menuBorderColor: Theme.menuBorder
    // Popups round at the 10 px step (workspace redesign §3.3: 8-10 for dialogs and floating
    // panels), one tier below cards.
    property real menuRadius: Theme.radiusMedium
    property real menuWidth: 280

    topMargin: 6
    bottomMargin: 6
    padding: 6
    width: control.menuWidth
    // A menu taller than the window used to push its last rows past the screen edge with no
    // way to reach them. QQuickMenu sizes itself from implicitHeight when it opens (an
    // imperative assignment that replaces a plain `height` binding), so the cap has to live
    // in implicitHeight. The style's content ListView then turns interactive and scrolls.
    // Measure the window, not the parent item: a menu's parent is the menu bar (or the anchor
    // item it was created for), whose height says nothing about the available space - reading
    // it clamped every menu to the 160 px floor. The floor keeps a popup that is still being
    // laid out from getting a negative size.
    implicitHeight: {
        const natural = control.implicitContentHeight + control.topPadding + control.bottomPadding;
        const windowItem = control.parent ? control.parent.Window.window : null;
        const available = windowItem ? windowItem.height : (control.parent ? control.parent.height : 0);
        if (available <= 0)
            return natural;
        return Math.min(natural, Math.max(160, available - 24));
    }
    popupType: Popup.Window
    cascade: true
    focus: true
    delegate: VcsMenuItem {}

    // Qt permits open() to be invoked on a disabled Popup. Close at the pre-show boundary so
    // neither automation nor a style-specific MenuBar delegate can create an empty window.
    onAboutToShow: {
        if (!control.enabled)
            control.close();
    }

    background: Rectangle {
        radius: control.menuRadius
        color: control.menuBackgroundColor
        border.width: 1
        // Rectangle replaces its fill at the border. Composite the hairline over the menu
        // first so the outer edge stays opaque over bright video as well as the center.
        border.color: Qt.tint(control.menuBackgroundColor, control.menuBorderColor)
    }
}
