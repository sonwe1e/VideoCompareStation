pragma ComponentBehavior: Bound

import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// Component-level contract for the extracted compact overflow menu: every row must read the
// context object it is given, never the workspace. A stub context proves the dependency is
// exactly the declared surface.
Item {
    id: root

    width: 400
    height: 400

    QtObject {
        id: stub

        property bool hasPair: true
        property bool hasPrimary: true
        property bool hasSecondary: false
        property bool hasFolders: false
        property bool editModeActive: false
        property bool hasEditSession: false
        property bool editComparisonTask: false
        property bool diffModeActive: false
        property bool alphaFilterEnabled: false
        property bool sidebarVisible: false
        property bool imageInspectorOpen: false
        property int backgroundMode: 0
        property int compareMode: 0
        property string closeSideBlockedReason: ""
        property var imageReview: null
        property var imageEdit: null
        property var reviewShell: null

        property int openedImages: 0
        property int backgroundSet: -1

        function setBackgroundMode(mode) {
            stub.backgroundSet = mode;
        }
        function setAlphaFilterEnabled(enabled) {
        }
        function beginImageEdit() {
        }
        function finishImageEdit() {
        }
        function compareEditRequested() {
        }
        function requestDiscardEdit() {
        }
        function openImageRequested() {
            stub.openedImages += 1;
        }
        function openPairRequested() {
        }
        function compareFoldersRequested() {
        }
        function addImageRequested() {
        }
        function swapSidesRequested() {
        }
        function replacePrimaryRequested() {
        }
        function replaceSecondaryRequested() {
        }
        function closeSide(slot) {
        }
        function showMarqueeNotice(text) {
        }
        function toggleSidebarRequested() {
        }
        function modeButton(mode) {
        }
        function compactOpenScaleDialog() {
        }
        function compactOpenFillDialog() {
        }
        function applyImageMirror(horizontal) {
        }
        function applyImageRotation(quarterTurns) {
        }
    }

    Dvs.CompactMoreMenu {
        id: menu

        context: stub
    }

    TestCase {
        name: "CompactMoreMenu"
        when: windowShown

        function test_rows_dispatch_through_the_context() {
            const openRow = findChild(menu, "imageCompactOpenSingleItem");
            verify(openRow !== null, "the open-image row must exist");
            openRow.triggered();
            compare(stub.openedImages, 1, "triggering a row must call the context intent");
        }

        function test_edit_toggle_text_follows_the_context() {
            const row = findChild(menu, "imageCompactEditToggleItem");
            verify(row !== null, "the edit-toggle row must exist");
            compare(row.text, "编辑画面");

            stub.editModeActive = true;
            compare(row.text, "返回查看", "the row must follow the context's edit state");
        }
    }
}
