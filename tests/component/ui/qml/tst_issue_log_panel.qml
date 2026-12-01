pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the extracted issue log panel. The stub model is the whole
// dependency surface, so the panel is driven the same way the shell drives it (status line,
// error line, row payloads) without a review session behind it.
//
// The panel is a fixed 320 px column anchored to the window's top/right/bottom. Its commands
// (close, capture, clear) must therefore stay inside that column for every status/error length
// and for the product's minimum window height: text that wraps must never push a command out of
// the panel, and the row list must be the only part that gives up height.
Item {
    id: root

    width: 960
    height: 900

    QtObject {
        id: stub

        property string statusText: "已记录问题 #2"
        property string lastError: ""
        property int count: 2
        property int restoreCalls: 0
        property var lastRestoreIndex: -1

        signal restoreRequested(var payload)

        function issueAt(index) {
            if (index === 0) {
                return {
                    "summary": "video · frame 120 · 2 source(s)",
                    "note": "artefact in the background",
                    "hasInterval": true
                };
            }
            return {
                "summary": "image · left.png · pair",
                "note": "",
                "hasInterval": false
            };
        }
        function restoreIssue(index) {
            stub.restoreCalls += 1;
            stub.lastRestoreIndex = index;
            stub.restoreRequested({
                "ok": true,
                "decision": "ready",
                "message": "ready"
            });
        }
        function clearIssues() {
            stub.count = 0;
        }
    }

    Dvs.IssueLogPanel {
        id: panel

        open: true
        model: stub
        primaryTextColor: "white"
        mutedTextColor: "gray"
    }

    SignalSpy {
        id: restoreSpy

        target: panel
        signalName: "restoreRequested"
    }

    SignalSpy {
        id: nearbySpy

        target: panel
        signalName: "nearbyFramesRequested"
    }

    SignalSpy {
        id: closeSpy

        target: panel
        signalName: "closeRequested"
    }

    SignalSpy {
        id: captureSpy

        target: panel
        signalName: "captureRequested"
    }

    TestCase {
        id: testCase

        name: "IssueLogPanel"
        when: windowShown

        // Scene coordinates, not local ones: the panel and its children live in different
        // parents, so comparing local x/y would compare unrelated coordinate systems.
        function sceneRect(item) {
            const origin = item.mapToItem(null, 0, 0);
            return {
                "left": origin.x,
                "top": origin.y,
                "right": origin.x + item.width,
                "bottom": origin.y + item.height
            };
        }

        function panelRect() {
            return sceneRect(panel);
        }

        function child(name) {
            const item = testCase.findChild(panel, name);
            verify(item !== null, "missing panel child: " + name);
            return item;
        }

        function listItem() {
            return child("issueLogList");
        }

        function commandRow() {
            // The command row is the parent of the capture button, wherever the panel puts it.
            return child("issueLogCaptureButton").parent;
        }

        function verifyInsidePanel(item, label) {
            const outer = panelRect();
            const inner = sceneRect(item);
            verify(inner.left >= outer.left - 0.5, label + " starts left of the panel: " + inner.left + " < " + outer.left);
            verify(inner.right <= outer.right + 0.5, label + " overflows the panel's right edge: " + inner.right + " > " + outer.right);
            verify(inner.top >= outer.top - 0.5, label + " starts above the panel: " + inner.top + " < " + outer.top);
            verify(inner.bottom <= outer.bottom + 0.5, label + " overflows the panel's bottom edge: " + inner.bottom + " > " + outer.bottom);
        }

        function test_close_button_stays_inside_the_panel() {
            for (const height of [900, 800, 640]) {
                root.height = height;
                wait(0);
                verifyInsidePanel(child("issueLogCloseButton"), "close button at height " + height);
            }
            root.height = 900;
            wait(0);
        }

        function test_commands_stay_inside_the_panel_when_status_and_error_wrap() {
            root.height = 640;
            // A realistic worst case: a wrapped status line plus a multi-line diagnostic error
            // (relocation failures report a machine-readable message under the status line).
            stub.statusText = "来源已移动或被修改，请先重定位";
            stub.lastError = "source-moved-or-modified-relocation-required";
            wait(0);

            verify(child("issueLogErrorText").visible, "the error line must be visible");
            verifyInsidePanel(child("issueLogCloseButton"), "close button with wrapped text");
            verifyInsidePanel(commandRow(), "command row with wrapped text");
            verifyInsidePanel(child("issueLogCaptureButton"), "capture command with wrapped text");
            verifyInsidePanel(child("issueLogClearButton"), "clear command with wrapped text");

            // The list gives up the height, not the commands: it must stay positive and above
            // the command row instead of overlapping it.
            const list = listItem();
            verify(list.height > 0, "the row list collapsed to " + list.height);
            verify(sceneRect(list).bottom <= sceneRect(commandRow()).top + 0.5, "the row list overlaps the command row");

            stub.statusText = "已记录问题 #2";
            stub.lastError = "";
            root.height = 900;
            wait(0);
        }

        function test_command_row_is_pinned_to_the_panel_bottom() {
            for (const height of [900, 800, 640]) {
                root.height = height;
                wait(0);
                const outer = panelRect();
                const row = sceneRect(commandRow());
                // 10 px is the panel's own content margin; the row must sit against it rather
                // than drift downward with the text above it.
                verify(Math.abs(outer.bottom - row.bottom - 10) <= 1, "command row is not pinned to the panel bottom at height " + height + ": panel bottom " + outer.bottom + ", row bottom " + row.bottom);
            }
            root.height = 900;
            wait(0);
        }

        function test_clicking_a_row_restores_once_and_the_diagnostic_button_does_not() {
            const list = listItem();
            const firstRow = list.itemAtIndex(0);
            const secondRow = list.itemAtIndex(1);
            verify(firstRow !== null && secondRow !== null, "the stub rows did not materialise");

            // Row 0 carries an interval, so it shows the diagnostic button; clicking that button
            // must open the card without also running the row's restore.
            const diagButton = testCase.findChild(firstRow, "issueLogDiagnosticButton");
            verify(diagButton !== null && diagButton.visible, "the diagnostic button is missing");
            nearbySpy.clear();
            restoreSpy.clear();
            stub.restoreCalls = 0;
            mouseClick(diagButton);
            compare(nearbySpy.count, 1, "the diagnostic button must request the nearby-frames card");
            compare(nearbySpy.signalArguments[0][0], 0);
            compare(stub.restoreCalls, 0, "the diagnostic button must not also restore the row");

            // A row click goes through the controller (restoreIssue), whose restoreRequested
            // signal is the single entry the panel forwards: one click, one restore.
            restoreSpy.clear();
            stub.restoreCalls = 0;
            mouseClick(secondRow, 20, secondRow.height / 2);
            compare(stub.restoreCalls, 1, "one row click must call restoreIssue exactly once");
            compare(stub.lastRestoreIndex, 1);
            compare(restoreSpy.count, 1, "one row click must emit exactly one restoreRequested");
        }

        function test_commands_are_wired_to_their_own_signals() {
            closeSpy.clear();
            captureSpy.clear();
            mouseClick(child("issueLogCloseButton"));
            compare(closeSpy.count, 1);
            mouseClick(child("issueLogCaptureButton"));
            compare(captureSpy.count, 1);
            mouseClick(child("issueLogClearButton"));
            compare(stub.count, 0);
        }
    }
}
