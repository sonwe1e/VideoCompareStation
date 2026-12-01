pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component contract for the workspace drop scrim. The shell owns the DropArea; this component
// only presents the state: it appears while a drag is acceptable, never takes the drag events,
// and names both drop intents (open/append on the canvas, replace on a source chip).
Item {
    id: root

    width: 960
    height: 640

    Dvs.WorkspaceDropOverlay {
        id: overlay

        anchors.fill: parent
        active: false
        accentColor: "#ff8800"
        primaryTextColor: "#ffffff"
        mutedTextColor: "#99aabb"
    }

    TestCase {
        name: "WorkspaceDropOverlay"
        when: windowShown

        function child(name) {
            const item = findChild(overlay, name);
            verify(item !== null, "missing overlay text: " + name);
            return item;
        }

        function test_hidden_until_a_drag_is_acceptable() {
            overlay.active = false;
            compare(overlay.visible, false);
            overlay.active = true;
            compare(overlay.visible, true);
            overlay.active = false;
            compare(overlay.visible, false);
        }

        function test_scrim_never_takes_the_drag_events() {
            compare(overlay.enabled, false);
        }

        function test_names_both_drop_intents() {
            verify(child("workspaceDropOverlayTitle").text.indexOf("松开") === 0,
                   "the title must say the drop opens the files");
            verify(child("workspaceDropOverlayHint").text.indexOf("源卡片") >= 0,
                   "the hint must name the chip-replace intent");
        }

        function test_content_stays_inside_the_window_at_the_minimum_size() {
            // The harness root is the 960x640 product minimum window.
            overlay.active = true;
            waitForRendering(overlay);
            for (const name of ["workspaceDropOverlayTitle", "workspaceDropOverlayHint"]) {
                const item = child(name);
                const origin = item.mapToItem(null, 0, 0);
                verify(origin.x >= 0 && origin.x + item.width <= root.width,
                       name + " overflows the window horizontally");
                verify(origin.y >= 0 && origin.y + item.height <= root.height,
                       name + " overflows the window vertically");
            }
            overlay.active = false;
        }

        function test_border_follows_the_accent() {
            compare(overlay.border.color.toString().toLowerCase(), "#ff8800");
        }
    }
}
