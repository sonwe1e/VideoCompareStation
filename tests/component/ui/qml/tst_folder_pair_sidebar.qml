pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contracts for the folder-pair sidebar rows. Each row is a status dot, the
// elided file name and up to two right-aligned badges: the case-conflict marker and the
// 仅 A / 仅 B label of a one-sided row. Datasets ship long names, so the elided name has to stop
// before the first visible badge instead of running underneath it.
Item {
    id: root

    width: 520
    height: 420

    // ListView accepts a JS array as its model, and the same object can serve as the sidebar's
    // pair-model bag, so one stub covers both uses without a real folder model.
    readonly property var pairRows: {
        const rows = [
            {
                "caseConflict": true,
                "caseConflictDetail": "A 侧 Shot.PNG 与 shot.png 折叠同名",
                "fileName": "frame_with_a_really_long_dataset_name_000001.png",
                "hasBoth": true,
                "hasLeft": true,
                "hasRight": true
            },
            {
                "caseConflict": false,
                "caseConflictDetail": "",
                "fileName": "frame_with_a_really_long_dataset_name_000002.png",
                "hasBoth": false,
                "hasLeft": true,
                "hasRight": false
            },
            {
                "caseConflict": false,
                "caseConflictDetail": "",
                "fileName": "short.png",
                "hasBoth": true,
                "hasLeft": true,
                "hasRight": true
            }
        ];
        rows.pairCount = rows.length;
        rows.completeCount = 2;
        rows.missingCount = 1;
        rows.conflictCount = 1;
        rows.currentPair = 0;
        rows.leftFolderName = "left_dataset_with_a_long_name";
        rows.rightFolderName = "right_dataset_with_a_long_name";
        rows.leftFolderPath = "C:/data/left_dataset_with_a_long_name";
        rows.rightFolderPath = "C:/data/right_dataset_with_a_long_name";
        rows.errorText = "";
        rows.pairUrlsAt = function(row) {
            const entry = rows[row];

            return {
                "caseConflict": entry.caseConflict,
                "caseConflictDetail": entry.caseConflictDetail,
                "hasBoth": entry.hasBoth,
                "hasLeft": entry.hasLeft,
                "hasRight": entry.hasRight,
                "row": row
            };
        };

        return rows;
    }

    Dvs.FolderPairSidebar {
        id: sidebar

        width: 240
        height: parent.height
        anchors.left: parent.left
        anchors.top: parent.top
        pairModel: root.pairRows
        hasFolders: true
    }

    TestCase {
        name: "FolderPairSidebar"
        when: windowShown

        // Scene-coordinate right edge of an item, measured in the sidebar.
        function rightEdge(item) {
            return item.mapToItem(sidebar, item.width, 0).x;
        }

        function leftEdge(item) {
            return item.mapToItem(sidebar, 0, 0).x;
        }

        // The report names the numbers, so a failure says how far the name ran under the badge.
        function expectNameStopsBefore(nameObjectName, badgeObjectName) {
            const name = findChild(sidebar, nameObjectName);
            const badge = findChild(sidebar, badgeObjectName);

            verify(name !== null, nameObjectName + " is missing");
            verify(badge !== null, badgeObjectName + " is missing");
            verify(badge.visible, badgeObjectName + " must be visible in this row");
            const nameRight = rightEdge(name);
            const badgeLeft = leftEdge(badge);

            verify(nameRight <= badgeLeft - 1,
                "elided name runs under the badge: nameRight=" + nameRight
                + " badgeLeft=" + badgeLeft);
        }

        function test_long_name_stops_before_the_conflict_badge() {
            expectNameStopsBefore("folderPairName-0", "folderPairConflictMark-0");
        }

        function test_long_name_stops_before_the_one_sided_label() {
            expectNameStopsBefore("folderPairName-1", "folderPairMissingLabel-1");
        }

        function test_rows_and_their_badges_stay_inside_the_sidebar() {
            for (let row = 0; row < 3; ++row) {
                const item = findChild(sidebar, "folderPairRow-" + row);

                verify(item !== null, "row " + row + " is missing");
                verify(rightEdge(item) <= sidebar.width + 0.5,
                    "row " + row + " overflows the sidebar: " + rightEdge(item));
            }
        }

        // A short name needs no elision, and the row keeps a usable name box for one.
        function test_short_name_keeps_a_usable_box() {
            const name = findChild(sidebar, "folderPairName-2");

            verify(name !== null);
            verify(name.width >= 40, "the name box collapsed: " + name.width);
        }
    }
}
