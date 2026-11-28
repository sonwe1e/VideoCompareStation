import QtQuick
import QtTest
import QtQuick.Controls
import "../../../../src/ui_qml/qml" as Dvs
import "../../../../src/ui_qml/qml/VcsTheme.js" as Theme

Item {
    width: 280
    height: 640

    ListModel {
        id: folder
        property int currentRow: 1
        property int pendingRow: -1
        property bool openPending: false
        property bool scanning: false
        property string folderName: "videos"
        property string folderPath: "/videos"
        property url folderUrl: "file:///videos"
        property int fileCount: count
        property int recentCurrentRow: 1
        property var recentFiles: [
            {fileName: "same-name.mp4", fileUrl: "file:///older/same-name.mp4"},
            {fileName: "very-long-current-video-name-to-ellide.mp4", fileUrl: "file:///videos/current.mp4"}
        ]
        ListElement { fileName: "clip1.mp4"; fileUrl: "file:///videos/clip1.mp4"; fileIsImage: false }
        ListElement { fileName: "clip2.mp4"; fileUrl: "file:///videos/clip2.mp4"; fileIsImage: false }
        ListElement { fileName: "clip3.mp4"; fileUrl: "file:///videos/clip3.mp4"; fileIsImage: false }
    }

    Dvs.VideoFolderSidebar {
        id: sidebar
        width: Theme.fileSidebarWidthDefault
        height: parent.height
        folderModel: folder
        property bool testFocusAfterDispatch: false
        onCompareRequested: if (testFocusAfterDispatch)
            nextDialog.open()
        property string testOpenReason: ""
        property string testCompareReason: ""
        fileActionState: url => ({openReason: testOpenReason, compareReason: testCompareReason})
    }

    Item { id: otherFocus }
    Component {
        id: freshSidebar
        Dvs.VideoFolderSidebar { width: Theme.fileSidebarWidthDefault; height: 320 }
    }
    Popup {
        id: nextDialog
        width: 180
        height: 100
        focus: true
        modal: true
    }

    SignalSpy { id: recentSpy; target: sidebar; signalName: "recentFileRequested" }
    SignalSpy { id: folderSpy; target: sidebar; signalName: "fileRequested" }
    SignalSpy { id: closeSpy; target: sidebar; signalName: "closeRequested" }

    SignalSpy { id: contextOpenSpy; target: sidebar; signalName: "contextOpenRequested" }
    SignalSpy { id: compareSpy; target: sidebar; signalName: "compareRequested" }

    TestCase {
        name: "VideoFileSidebar"
        when: windowShown

        function init() {
            findChild(sidebar, "videoFileContextMenu").close();
            nextDialog.close();
            sidebar.testFocusAfterDispatch = false;
            sidebar.visible = true;
            sidebar.testOpenReason = "";
            sidebar.testCompareReason = "";
            sidebar.actionRevision = "";
            contextOpenSpy.clear();
            compareSpy.clear();
            sidebar.height = 640;
            sidebar.showRecent = false;
            sidebar.errorText = "";
            folder.scanning = false;
            recentSpy.clear();
            folderSpy.clear();
            closeSpy.clear();
            wait(30);
        }

        function cleanup() {
            findChild(sidebar, "videoFileContextMenu").close();
            wait(30);
        }

        function settleContextMenu() {
            // opened=true fires before the menu's content column completes its first
            // layout pass: on Windows/Qt 6.11.1 the content height stays 0 for another
            // frame or two, and mouseClick on an item mapped through the un-laid-out
            // column misses the popup (probe evidence: content height 0 -> 70 within
            // 50 ms). Wait for the real layout before any menu-item mouse click.
            // 1500 ms (30x the observed settle) instead of the 5 s default: when the
            // desktop stops polishing popups (unattended full-matrix nights), each
            // waiter must fail fast, not spend 5 s — thirteen 5 s penalties are what
            // turned two real interaction failures into opaque ctest Timeouts
            // (out/verification/final-ui-fullmatrix.log, 2026-10-24).
            const menu = findChild(sidebar, "videoFileContextMenu");
            // A popup content column lays out during the render loop, and this harness does not
            // render unless something asks it to: wait() alone leaves the height at zero forever
            // and every menu interaction then fails as if the product were broken. Ask for real
            // frames (grabImage forces one; waitForRendering waits for it) before measuring.
            for (let attempt = 0; attempt < 10 && menu.contentItem.height <= 8; ++attempt) {
                waitForRendering(sidebar);
                grabImage(sidebar);
            }
            tryVerify(function() { return menu.contentItem.height > 8; }, 1500);
        }

        function rowActionData() {
            return [{tag: "folder", recent: false}, {tag: "recent", recent: true}];
        }

        function actionRow(recent, index) {
            sidebar.showRecent = recent;
            const list = findChild(sidebar, recent ? "videoRecentFileList" : "videoFolderFileList");
            let row = null;
            tryVerify(function() { row = list.itemAtIndex(index); return row !== null; });
            return row;
        }

        function actionButton(recent, index) {
            return findChild(sidebar, (recent ? "videoRecentRowMenu-" : "videoFolderRowMenu-") + index);
        }

        function test_rowActionVisibleOnHoverAndKeyboardTarget_data() { return rowActionData(); }
        function test_rowActionVisibleOnHoverAndKeyboardTarget(data) {
            const row = actionRow(data.recent, 0);
            const button = actionButton(data.recent, 0);
            sidebar.forceActiveFocus();
            mouseMove(sidebar, sidebar.width - 2, sidebar.height - 2, 50);
            const idleVisible = button.visible;
            mouseMove(row, 20, 20, 50);
            const hoverVisible = button.visible;
            mouseMove(sidebar, sidebar.width - 2, sidebar.height - 2, 50);
            row.forceActiveFocus(Qt.TabFocusReason);
            compare([idleVisible, hoverVisible, button.visible], [false, true, true]);
        }

        function test_rowActionCapturesUrlWithoutOpeningRow_data() { return rowActionData(); }
        function test_rowActionCapturesUrlWithoutOpeningRow(data) {
            const row = actionRow(data.recent, 0);
            const button = actionButton(data.recent, 0);
            const expected = row.contextUrl.toString();
            mouseMove(row, 20, 20, 50);
            mouseClick(button);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true, 1000);
            settleContextMenu();
            compare(folderSpy.count + recentSpy.count + contextOpenSpy.count + compareSpy.count, 0);
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 1;
            mouseClick(findChild(sidebar, "videoFileContextCompare"));
            compare(compareSpy.signalArguments[0][0].toString(), expected);
        }

        function test_rowActionEscapeRestoresNavigation_data() { return rowActionData(); }
        function test_rowActionEscapeRestoresNavigation(data) {
            const row = actionRow(data.recent, 0);
            const button = actionButton(data.recent, 0);
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            sidebar.forceActiveFocus();
            mouseMove(row, 20, 20, 50);
            mouseClick(button);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true, 1000);
            keyClick(Qt.Key_Escape);
            tryCompare(list, "activeFocus", true, 1000);
            keyClick(Qt.Key_Return);
            const spy = data.recent ? recentSpy : folderSpy;
            compare(spy.signalArguments[0][0], 0);
            keyClick(Qt.Key_Menu);
            tryVerify(function() { return menu.opened && menu.targetUrl.toString() === row.contextUrl.toString(); }, 1000);
            keyClick(Qt.Key_Escape);
        }

        function test_rowActionPreservesDisabledAndRevisionGuards_data() { return rowActionData(); }
        function test_rowActionPreservesDisabledAndRevisionGuards(data) {
            const row = actionRow(data.recent, 0);
            sidebar.testCompareReason = "当前已有 3 个视频，请先移除一个";
            mouseMove(row, 20, 20, 50);
            mouseClick(actionButton(data.recent, 0));
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true, 1000);
            settleContextMenu();
            verify(!findChild(sidebar, "videoFileContextCompare").enabled);
            sidebar.actionRevision = "new-session";
            tryCompare(menu, "visible", false, 1000);
        }

        function test_hiddenRowActionHasNoTabOrAccessibleEntry_data() { return rowActionData(); }
        function test_hiddenRowActionHasNoTabOrAccessibleEntry(data) {
            actionRow(data.recent, 0);
            const button = actionButton(data.recent, 0);
            sidebar.forceActiveFocus();
            mouseMove(sidebar, sidebar.width - 2, sidebar.height - 2);
            tryCompare(button, "visible", false, 1000);
            verify(!button.activeFocusOnTab);
            verify(button.Accessible.ignored);
        }

        function test_compactRowActionReservesFilenameSpace_data() { return rowActionData(); }
        function test_compactRowActionReservesFilenameSpace(data) {
            sidebar.height = 320;
            const row = actionRow(data.recent, 1);
            const button = actionButton(data.recent, 1);
            row.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(button, "visible", true, 1000);
            const labelRight = row.contentItem.mapToItem(row, row.contentItem.width, 0).x;
            verify(labelRight <= button.x - 4);
        }

        function test_rowActionDoesNotRestoreStaleFocus_data() {
            const cases = [];
            for (const recent of [false, true]) {
                for (const reason of ["dispatch", "revision", "hide", "tab"])
                    cases.push({tag: (recent ? "recent-" : "folder-") + reason, recent: recent, reason: reason});
            }
            return cases;
        }
        function test_rowActionDoesNotRestoreStaleFocus(data) {
            const row = actionRow(data.recent, 0);
            mouseMove(row, 20, 20, 50);
            mouseClick(actionButton(data.recent, 0));
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true, 1000);
            settleContextMenu();
            if (data.reason === "dispatch") {
                sidebar.testFocusAfterDispatch = true;
                mouseClick(findChild(sidebar, "videoFileContextCompare"));
                tryVerify(function() { return nextDialog.opened && !menu.visible; }, 1000);
                verify(nextDialog.activeFocus);
            } else {
                otherFocus.forceActiveFocus();
                if (data.reason === "revision")
                    sidebar.actionRevision = "new-session";
                else if (data.reason === "hide")
                    sidebar.visible = false;
                else
                    sidebar.showRecent = !data.recent;
                tryCompare(menu, "visible", false, 1000);
                verify(otherFocus.activeFocus);
            }
        }

        function test_rowActionRecentRemainsUsableWhileFolderScans() {
            test_historyRemainsUsableDuringFolderScanAndError();
            const row = actionRow(true, 0);
            mouseMove(row, 20, 20, 50);
            mouseClick(actionButton(true, 0));
            tryCompare(findChild(sidebar, "videoFileContextMenu"), "opened", true, 1000);
        }

        function test_rightClickDoesNotOpenAndUsesCapturedUrl_data() {
            return [{tag: "folder", recent: false}, {tag: "recent", recent: true}];
        }

        function test_rightClickDoesNotOpenAndUsesCapturedUrl(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            let row = null;
            tryVerify(function() { row = list.itemAtIndex(0); return row !== null; });
            const expected = row.contextUrl.toString();
            mouseClick(row, 20, 20, Qt.RightButton);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true);
            compare(folderSpy.count, 0);
            compare(recentSpy.count, 0);
            compare(contextOpenSpy.count, 0);
            compare(compareSpy.count, 0);
            compare(menu.targetUrl.toString(), expected);
            compare(folder.currentRow, 1);
            // The list index may move after the context target has been captured.
            list.currentIndex = 1;
            const originalRecent = folder.recentFiles;
            if (data.recent)
                folder.recentFiles = originalRecent.slice().reverse();
            settleContextMenu();
            mouseClick(findChild(sidebar, "videoFileContextCompare"));
            if (data.recent)
                folder.recentFiles = originalRecent;
            compare(compareSpy.count, 1);
            compare(compareSpy.signalArguments[0][0].toString(), expected);
            compare(folderSpy.count, 0);
            compare(recentSpy.count, 0);
        }

        function test_keyboardMenuOpenAndEscape_data() {
            return [
                {tag: "folder-menu", recent: false, key: Qt.Key_Menu, modifiers: Qt.NoModifier},
                {tag: "recent-shift-f10", recent: true, key: Qt.Key_F10, modifiers: Qt.ShiftModifier}
            ];
        }

        function test_keyboardMenuOpenAndEscape(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 1;
            list.forceActiveFocus();
            keyClick(data.key, data.modifiers);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true);
            keyClick(Qt.Key_Escape);
            tryCompare(menu, "visible", false);
            compare(folderSpy.count, 0);
            compare(recentSpy.count, 0);
            compare(compareSpy.count, 0);
            list.forceActiveFocus();
            keyClick(data.key, data.modifiers);
            tryCompare(menu, "opened", true);
            settleContextMenu();
            mouseClick(findChild(sidebar, "videoFileContextOpen"));
            compare(contextOpenSpy.count, 1);
            compare(contextOpenSpy.signalArguments[0][0].toString(), list.itemAtIndex(1).contextUrl.toString());
            compare(folderSpy.count, 0);
            compare(recentSpy.count, 0);
        }

        function test_disabledReasonAndRevisionClose() {
            sidebar.testCompareReason = "当前已有 3 个视频，请先移除一个";
            const row = findChild(sidebar, "videoFolderFileList").itemAtIndex(0);
            mouseClick(row, 20, 20, Qt.RightButton);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true);
            const compareItem = findChild(sidebar, "videoFileContextCompare");
            verify(!compareItem.enabled);
            verify(findChild(sidebar, "videoFileContextOpen").enabled);
            compare(findChild(sidebar, "videoFileContextReason").text, sidebar.testCompareReason);
            mouseClick(compareItem);
            compare(compareSpy.count, 0);
            menu.close();
            tryCompare(menu, "visible", false);
            mouseClick(row, 20, 20, Qt.RightButton);
            tryCompare(menu, "opened", true);
            sidebar.actionRevision = "new-session";
            tryCompare(menu, "visible", false);
            sidebar.testOpenReason = "视频已移动、删除或不可读取";
            mouseClick(row, 20, 20, Qt.RightButton);
            tryCompare(menu, "opened", true);
            verify(!findChild(sidebar, "videoFileContextOpen").enabled);
            compare(findChild(sidebar, "videoFileContextReason").text, sidebar.testOpenReason);
            keyClick(Qt.Key_Escape);
            compare(contextOpenSpy.count, 0);
            compare(folderSpy.count, 0);
        }

        function test_keyboardActionDoesNotLeakToList_data() {
            return [{tag: "folder-open", recent: false, downs: 1},
                    {tag: "recent-compare", recent: true, downs: 2}];
        }
        function test_keyboardActionDoesNotLeakToList(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 1;
            list.forceActiveFocus();
            keyClick(Qt.Key_Menu);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true);
            for (let i = 0; i < data.downs; ++i)
                keyClick(Qt.Key_Down);
            keyClick(Qt.Key_Return);
            tryCompare(menu, "visible", false);
            compare(folderSpy.count, 0);
            compare(recentSpy.count, 0);
            compare(contextOpenSpy.count, data.downs === 1 ? 1 : 0);
            compare(compareSpy.count, data.downs === 2 ? 1 : 0);
        }

        function test_keyboardSelectionShowsTargetWithoutChangingPlayingRow_data() {
            return [{tag: "folder", recent: false}, {tag: "recent", recent: true}];
        }

        function test_keyboardSelectionShowsTargetWithoutChangingPlayingRow(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 1;
            list.forceActiveFocus();
            keyClick(Qt.Key_Up);
            compare(list.currentIndex, 0);
            const target = list.itemAtIndex(0);
            const playing = list.itemAtIndex(1);
            verify(target !== null && playing !== null);
            verify(!target.highlighted && playing.highlighted);
            compare(target.background.border.width, 1);
            compare(String(target.background.border.color), Theme.focus);
            compare(playing.background.border.width, 0);
            keyClick(Qt.Key_Return);
            const requested = data.recent ? recentSpy : folderSpy;
            compare(requested.count, 1);
            compare(requested.signalArguments[0][0], 0);
            keyClick(Qt.Key_Down);
            compare(list.currentIndex, 1);
            compare(target.background.border.width, 0);
            compare(playing.background.border.width, 1);
        }

        function test_focusedDelegateAndKeyboardMenuShareOneTarget_data() {
            return [{tag: "folder", recent: false}, {tag: "recent", recent: true}];
        }

        function test_focusedDelegateAndKeyboardMenuShareOneTarget(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 1;
            const row = list.itemAtIndex(0);
            verify(row !== null);
            row.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(row, "activeFocus", true);
            compare(list.currentIndex, 0);
            compare(row.background.border.width, 1);
            keyClick(Qt.Key_Menu);
            const menu = findChild(sidebar, "videoFileContextMenu");
            tryCompare(menu, "opened", true);
            compare(menu.targetUrl.toString(), row.contextUrl.toString());
            keyClick(Qt.Key_Escape);
            tryCompare(menu, "visible", false);
            compare(folderSpy.count + recentSpy.count + contextOpenSpy.count + compareSpy.count, 0);
        }

        function test_leavingListRemovesFocusRingWithoutOpening_data() {
            return [{tag: "folder", recent: false}, {tag: "recent", recent: true}];
        }

        function test_leavingListRemovesFocusRingWithoutOpening(data) {
            sidebar.showRecent = data.recent;
            const list = findChild(sidebar, data.recent ? "videoRecentFileList" : "videoFolderFileList");
            list.currentIndex = 0;
            list.forceActiveFocus();
            const row = list.itemAtIndex(0);
            verify(row !== null);
            compare(row.background.border.width, 1);
            sidebar.forceActiveFocus();
            tryCompare(list, "activeFocus", false);
            compare(row.background.border.width, 0);
            compare(list.currentIndex, 0);
            compare(folderSpy.count + recentSpy.count, 0);
        }

        function test_tabsRowsAndCurrentHighlight() {
            const fileList = findChild(sidebar, "videoFolderFileList");
            const recentList = findChild(sidebar, "videoRecentFileList");
            verify(fileList.visible);
            verify(!recentList.visible);
            mouseClick(findChild(sidebar, "videoRecentTab"));
            verify(sidebar.showRecent);
            verify(!fileList.visible);
            verify(recentList.visible);
            tryCompare(recentList, "count", 2);
            let row = null;
            tryVerify(function() { row = recentList.itemAtIndex(1); return row !== null; });
            verify(row.highlighted);
            compare(row.text, "very-long-current-video-name-to-ellide.mp4");
            mouseClick(row);
            compare(recentSpy.count, 1);
            compare(recentSpy.signalArguments[0][0], 1);
            compare(folderSpy.count, 0);
            mouseClick(findChild(sidebar, "videoFolderTab"));
            verify(!sidebar.showRecent);
            tryVerify(function() { row = fileList.itemAtIndex(1); return row !== null; });
            verify(row.highlighted);
            mouseClick(row);
            compare(folderSpy.count, 1);
            compare(folderSpy.signalArguments[0][0], 1);
        }

        function test_history_delegates_wait_for_first_visit_and_retain_navigation() {
            const panel = createTemporaryObject(freshSidebar, sidebar.parent, { folderModel: folder });
            verify(panel);
            const files = findChild(panel, "videoFolderFileList");
            const history = findChild(panel, "videoRecentFileList");
            files.forceLayout();
            history.forceLayout();
            compare(files.count, folder.count);
            verify(files.itemAtIndex(folder.currentRow) !== null);
            verify(folder.recentFiles.length > 0);
            compare(history.count, 0);
            verify(history.itemAtIndex(0) === null);

            mouseClick(findChild(panel, "videoRecentTab"));
            tryCompare(history, "count", folder.recentFiles.length);
            history.forceLayout();
            const selected = history.itemAtIndex(1);
            verify(selected !== null);
            history.currentIndex = 1;
            mouseClick(findChild(panel, "videoFolderTab"));
            mouseClick(findChild(panel, "videoRecentTab"));
            compare(history.currentIndex, 1);
            compare(history.itemAtIndex(1), selected);
        }

        function test_historyRemainsUsableDuringFolderScanAndError() {
            sidebar.showRecent = true;
            folder.scanning = true;
            sidebar.errorText = "无法打开该视频，原视频保持不变。";
            const list = findChild(sidebar, "videoRecentFileList");
            let row = null;
            tryVerify(function() { row = list.itemAtIndex(0); return row !== null; });
            verify(row.enabled);
            verify(!row.highlighted);
            verify(list.height > 100);
            mouseClick(row);
            compare(recentSpy.count, 1);
            compare(recentSpy.signalArguments[0][0], 0);
            list.forceActiveFocus();
            list.currentIndex = 1;
            keyClick(Qt.Key_Return);
            compare(recentSpy.count, 2);
            compare(recentSpy.signalArguments[1][0], 1);
        }

        function test_compactFolderKeepsClickableRowsWithError() {
            sidebar.height = 320;
            sidebar.errorText = "视频已被移动或无法读取，请检查文件路径后重新打开，原视频保持不变。";
            wait(30);
            const list = findChild(sidebar, "videoFolderFileList");
            verify(list.height >= 42, "folder list height " + list.height + " (sidebar " + sidebar.height + ", error lines " + Math.round(sidebar.errorText.length) + ")");
            const row = list.itemAtIndex(1);
            verify(row !== null);
            verify(row.highlighted);
            mouseClick(row);
            compare(folderSpy.count, 1);
        }

        function test_repeatedTabsKeepSelectionAndNoImplicitOpen() {
            for (let index = 0; index < 3; ++index) {
                mouseClick(findChild(sidebar, "videoRecentTab"));
                mouseClick(findChild(sidebar, "videoRecentTab"));
                verify(sidebar.showRecent);
                verify(findChild(sidebar, "videoRecentTab").checked);
                mouseClick(findChild(sidebar, "videoFolderTab"));
                verify(!sidebar.showRecent);
            }
            compare(recentSpy.count, 0);
            compare(folderSpy.count, 0);
            compare(folder.currentRow, 1);
        }

        // The shared sidebar now has a fixed width and keeps four equal buttons in a 2x2
        // grid, including while switching to history. File names retain their padding.
        function test_headerButtonsKeepTwoByTwoGridAtFixedWidth() {
            const withinPanel = function (item) {
                const origin = item.mapToItem(sidebar, 0, 0);
                return origin.x + item.width <= sidebar.width + 0.5;
            };
            wait(30);
            const folderTab = findChild(sidebar, "videoFolderTab");
            const recentTab = findChild(sidebar, "videoRecentTab");
            const choose = findChild(sidebar, "videoFolderChooseButton");
            const refresh = findChild(sidebar, "videoFolderRefreshButton");
            verify(folderTab.visible && recentTab.visible && choose.visible && refresh.visible);
            compare(folderTab.y, recentTab.y);
            compare(choose.y, refresh.y);
            verify(choose.y >= folderTab.y + folderTab.height);
            compare(folderTab.width, recentTab.width);
            compare(choose.width, folderTab.width);
            compare(refresh.width, folderTab.width);
            verify(withinPanel(folderTab));
            verify(withinPanel(recentTab));
            verify(withinPanel(choose));
            verify(withinPanel(refresh));
            const list = findChild(sidebar, "videoFolderFileList");
            let row = null;
            tryVerify(function () {
                row = list.itemAtIndex(0);
                return row !== null;
            });
            verify(row.leftPadding >= 10, "file names keep breathing room from the border");
            sidebar.showRecent = true;
            wait(30);
            verify(choose.visible && refresh.visible);
            compare(folderTab.y, recentTab.y);
            compare(choose.y, refresh.y);
            compare(sidebar.width, Theme.fileSidebarWidthDefault);
        }
        function test_compactTitleKeepsTheItemCountThatTheCompactTierHides() {
            const title = findChild(sidebar, "videoFolderTitle");
            verify(title !== null, "the header title must exist");
            sidebar.showRecent = false;
            sidebar.height = 640;
            wait(30);
            compare(title.text, "文件与历史", "a tall panel shows the plain title");
            sidebar.height = 320;
            wait(30);
            const list = findChild(sidebar, "videoFolderFileList");
            verify(list.count > 0, "the fixture has entries to count");
            verify(title.text.indexOf("·") >= 0, "the compact title carries the count that the hidden row would show: " + title.text);
            verify(title.text.indexOf(String(list.count)) >= 0, "the count must be the visible list count: " + title.text + " vs " + list.count);
            // The fixture deliberately holds more folder entries than recent ones, so this can tell
            // "follows the visible tab" apart from "always counts the folder list".
            sidebar.height = 320;
            sidebar.showRecent = true;
            wait(30);
            const recent = findChild(sidebar, "videoRecentFileList");
            verify(recent.count > 0, "the fixture has recent entries to count");
            verify(recent.count !== list.count, "the two counts must differ or this cannot discriminate");
            verify(title.text.indexOf(String(recent.count)) >= 0, "the recent tab must show its own count: " + title.text + " vs " + recent.count);
            sidebar.showRecent = false;
            sidebar.height = 640;
            wait(30);
        }

    }
}
