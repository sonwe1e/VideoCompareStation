import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs
import "../../../../src/ui_qml/qml/WindowTitle.js" as WindowTitle

Item {
    id: root

    width: 960
    height: 640

    Dvs.EmptyReviewView {
        id: emptyView
        anchors.fill: parent
        accentColor: "#4b8df8"
        textColor: "#f3f6fb"
        mutedTextColor: "#93a2ba"
    }

    Component {
        id: entryComponent

        Dvs.EmptyReviewView {}
    }

    Component {
        id: signalSpy

        SignalSpy {}
    }

    Dvs.PlayerOsc {
        id: hiddenOsc
        width: root.width
        controllerState: 2
        playing: false
        timelineEnabled: false
        currentFrame: -1
        totalFrames: 0
        progress: 0
        timecodeText: "00:00:00:00"
        markers: []
        actions: QtObject {}
        focusTarget: emptyView
        canFirst: false
        canPrevious: false
        canPlay: false
        canPause: false
        canNext: false
        canLast: false
        anchors.bottom: root.bottom
    }

    TestCase {
        name: "EmptyReviewView"
        when: windowShown

        function entryButtons(view) {
            return ["emptyOpenFilesButton", "emptyOpenFolderButton", "emptyOpenImagePairButton", "emptyCompareFoldersButton"].map(name => findChild(view, name));
        }

        function fullyVisibleIn(view, item) {
            const p = item.mapToItem(view, 0, 0);
            return p.x >= 0 && p.y >= 0 && p.x + item.width <= view.width && p.y + item.height <= view.height;
        }

        function test_short_stage_keeps_the_whole_card_on_screen() {
            const view = createTemporaryObject(entryComponent, root, { width: 640, height: 300 });
            verify(view);
            const card = findChild(view, "emptyReviewCard");
            verify(card);
            tryVerify(() => fullyVisibleIn(view, card));
            for (const button of entryButtons(view)) {
                verify(fullyVisibleIn(view, button), button.objectName);
                verify(button.height >= 36);
            }
        }

        function test_secondary_entries_reflow_at_the_label_width_data() {
            return [{tag: "chinese"}, {tag: "english", labels: ["Open Files…", "Open Folder…", "Open Image Pair…", "Compare Folders…"]}];
        }

        function test_secondary_entries_reflow_at_the_label_width(data) {
            const view = createTemporaryObject(entryComponent, root, { width: 320, height: 640 });
            verify(view);
            const buttons = entryButtons(view);
            if (data.labels) {
                for (let i = 0; i < buttons.length; ++i)
                    buttons[i].text = data.labels[i];
            }
            const secondary = buttons.slice(1);
            const grid = secondary[0].parent;
            const naturalWidth = Math.max(...secondary.map(b => Math.ceil(b.contentItem.implicitWidth) + b.leftPadding + b.rightPadding));
            const required = 3 * naturalWidth + 2 * grid.spacing;
            // Find the viewport width where the actual typeface first fits the three slots.
            // This does not assume a particular font or fixed amount of card padding.
            let threshold = 320;
            while (grid.width < required && threshold < 640)
                view.width = ++threshold;
            verify(threshold > 320 && threshold < 640);
            for (const delta of [-1, 0, 1]) {
                view.width = threshold + delta;
                tryVerify(() => delta < 0 ? secondary[0].y < secondary[1].y && secondary[1].y < secondary[2].y : secondary.every(b => b.y === secondary[0].y));
                for (const button of secondary) {
                    verify(!button.contentItem.truncated, button.text);
                    verify(button.contentItem.implicitWidth <= button.availableWidth, button.text);
                }
            }
        }

        function test_tab_reveals_and_activates_each_entry_in_a_short_column() {
            const view = createTemporaryObject(entryComponent, root, { width: 320, height: 280 });
            verify(view);
            const buttons = entryButtons(view);
            const signals = ["openFilesRequested", "openVideoFolderRequested", "openImagePairRequested", "compareFoldersRequested"];
            const spies = signals.map(s => createTemporaryObject(signalSpy, root, {target: view, signalName: s}));
            view.focusPrimaryEntry();
            for (let i = 0; i < buttons.length; ++i) {
                if (i)
                    keyClick(Qt.Key_Tab);
                tryVerify(() => buttons[i].activeFocus && fullyVisibleIn(view, buttons[i]), 1000, buttons[i].objectName);
                verify(!buttons[i].contentItem.truncated, buttons[i].text);
                keyClick(Qt.Key_Space);
                compare(spies[i].count, 1);
            }
            for (let i = buttons.length - 2; i >= 0; --i) {
                keyClick(Qt.Key_Backtab);
                tryVerify(() => buttons[i].activeFocus && fullyVisibleIn(view, buttons[i]));
            }
        }

        // A window title that never changes makes two review windows indistinguishable in the taskbar.
    // The composition is a pure function, so the rule is checked here rather than through a window.
    function test_window_title_names_the_open_task() {
        compare(WindowTitle.compose("", "2.7.0"), "CompareStation 2.7.0 — 视觉审查",
                "with nothing open the title is the product and version");
        compare(WindowTitle.compose("", ""), "CompareStation — 视觉审查",
                "a build without a version still gets a complete title");
        compare(WindowTitle.compose("A ↔ B", "2.7.0"), "A ↔ B — CompareStation",
                "an open task leads the title, so the taskbar shows what is being reviewed");
        // Whitespace is not a task: a tab whose title is blank must not produce " — CompareStation".
        compare(WindowTitle.compose("   ", "2.7.0"), "CompareStation 2.7.0 — 视觉审查",
                "a blank task title falls back to the product title");
    }
    // Which task names the window. Exercised here with plain arrays so the precedence rule does not
    // need a live task; the window wiring has its own contract case.
    function test_window_title_picks_the_task_that_names_it() {
        compare(WindowTitle.pickTask([], 0, [], 0), "", "nothing open names nothing");
        compare(WindowTitle.pickTask(undefined, 0, undefined, 0), "", "absent lists name nothing");
        const videoTabs = [{ "title": "坑位比对" }];
        const imageTabs = [{ "title": "第 2 对" }];
        compare(WindowTitle.pickTask(videoTabs, 0, imageTabs, 0), "坑位比对",
                "the video workspace wins when it has a named task");
        compare(WindowTitle.pickTask(videoTabs, 3, imageTabs, 0), "第 2 对",
                "an index past the end of the video list falls through to the image workspace");
        const blankVideo = [{ "title": "   " }];
        compare(WindowTitle.pickTask(blankVideo, 0, imageTabs, 0), "第 2 对",
                "a blank task title never wins");
        compare(WindowTitle.pickTask(videoTabs, 0, imageTabs, 9), "坑位比对",
                "the image index being stale does not drop the video name");
    }
    function test_empty_state_has_no_transport() {
            verify(emptyView.visible);
            verify(!hiddenOsc.visible);
        }

        // The first screen and the File menu must name the same keys. The catalog is the single source
    // for both, and this case keeps the card's help texts tied to it rather than to a stale copy.
    function test_entry_help_texts_name_their_catalog_shortcut() {
        const expected = [
            ["emptyOpenFilesButton", "Ctrl+O"],
            ["emptyOpenFolderButton", "Ctrl+Alt+O"],
            ["emptyOpenImagePairButton", "Ctrl+Shift+I"],
            ["emptyCompareFoldersButton", "Ctrl+Shift+F"]
        ];
        for (let index = 0; index < expected.length; ++index) {
            const button = findChild(emptyView, expected[index][0]);
            verify(button, expected[index][0]);
            verify(button.helpText.indexOf(expected[index][1]) >= 0,
                   expected[index][0] + " must name " + expected[index][1] + ", got: " + button.helpText);
        }
    }
    function test_entry_points_remain_inside_card_at_supported_sizes() {
            const names = ["emptyOpenFilesButton", "emptyOpenFolderButton", "emptyOpenImagePairButton", "emptyCompareFoldersButton"];
            const sizes = [[960, 640], [1280, 720], [1920, 1080]];
            const card = findChild(emptyView, "emptyReviewCard");
            verify(card);
            for (let s = 0; s < sizes.length; ++s) {
                root.width = sizes[s][0];
                root.height = sizes[s][1];
                wait(30);
                for (let i = 0; i < names.length; ++i) {
                    const button = findChild(emptyView, names[i]);
                    verify(button && button.visible && button.enabled, names[i]);
                    const point = button.mapToItem(card, 0, 0);
                    verify(point.x >= 0 && point.y >= 0, names[i]);
                    verify(point.x + button.width <= card.width, names[i]);
                    verify(point.y + button.height <= card.height, names[i]);
                    verify(button.height >= 32, names[i]);
                    verify(button.contentItem.implicitWidth <= button.availableWidth, names[i] + " label fits");
                }
            }
            root.width = 960;
            root.height = 640;
        }
    }
}
