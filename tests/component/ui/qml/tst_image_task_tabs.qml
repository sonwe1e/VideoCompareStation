import QtQuick
import QtTest
import "../../../../src/ui_qml/qml" as Dvs

// The strip is presentation-only: it must render one clickable tab per task, keep the close
// and middle-click routes distinct, and show the dirty marker only on the owning tab.
Item {
    id: root

    width: 760
    height: 160

    Dvs.ImageTaskTabs {
        id: tabs

        objectName: "imageTaskTabsTest"
        width: parent.width
        height: 34
        activeIndex: 0
        dirtyIndex: 1
        tabsModel: [
            {
                index: 0,
                title: "left.png",
                detail: "C:/images/left.png",
                loading: false,
                active: true,
                primaryPath: "C:/images/left.png",
                secondaryPath: ""
            },
            {
                index: 1,
                title: "right.png  ↔  reference.png",
                detail: "C:/images/right.png\nC:/images/reference.png",
                loading: false,
                active: false,
                primaryPath: "C:/images/right.png",
                secondaryPath: "C:/images/reference.png"
            }
        ]
    }

    // A second strip for the pointer-state contract: the synthetic pointer outlives a test case,
    // so the state readings get a strip of their own positioned away from the helpers above.
    Dvs.ImageTaskTabs {
        id: stateTabs

        objectName: "imageTaskTabsStateTest"
        y: 110
        width: parent.width
        height: 34
        activeIndex: 0
        tabsModel: [
            {
                index: 0,
                title: "a.png",
                detail: "",
                loading: false,
                active: true,
                primaryPath: "C:/images/a.png",
                secondaryPath: ""
            },
            {
                index: 1,
                title: "b.png",
                detail: "",
                loading: false,
                active: false,
                primaryPath: "C:/images/b.png",
                secondaryPath: ""
            }
        ]
    }

    SignalSpy {
        id: activatedSpy

        target: tabs
        signalName: "tabActivated"
    }

    Component {
        id: imageStrip
        Dvs.ImageTaskTabs {
            width: 300
            y: 60
            height: 36
            property int closedIndex: -1
            onTabActivated: index => activeIndex = index
            onTabCloseRequested: index => closedIndex = index
        }
    }
    Component {
        id: videoStrip
        Dvs.VideoTaskTabs {
            width: 300
            y: 60
            height: 36
            property int closedIndex: -1
            onTabActivated: index => activeIndex = index
            onTabCloseRequested: index => closedIndex = index
        }
    }

    SignalSpy {
        id: closeSpy

        target: tabs
        signalName: "tabCloseRequested"
    }

    TestCase {
        name: "ImageTaskTabs"
        when: windowShown

        function test_keyboardSelectionAndOverflow_data() {
            return [{ tag: "image", component: imageStrip, prefix: "image" },
                { tag: "video", component: videoStrip, prefix: "video" }];
        }

        function test_keyboardSelectionAndOverflow(data) {
            const model = [];
            for (let i = 0; i < 8; ++i)
                model.push({ title: "long-full-title-" + i + "-reference-and-original-comparison.png", detail: "C:/images/full-original-path-" + i + ".png", loading: false, restoring: false, sourceCount: 2 });
            const strip = createTemporaryObject(data.component, root, { tabsModel: model, activeIndex: 0 });
            verify(strip !== null);
            const list = findChild(strip, data.prefix + "TaskTabList");
            tryCompare(list, "count", 8);
            const first = list.itemAtIndex(0);
            verify(first !== null);
            first.forceActiveFocus(Qt.TabFocusReason);
            tryCompare(first, "activeFocus", true);
            compare(first.Accessible.role, Accessible.PageTab);
            compare(first.Accessible.name, model[0].title);
            verify(first.Accessible.selected);
            keyClick(Qt.Key_End);
            tryCompare(strip, "activeIndex", 7);
            tryVerify(() => list.itemAtIndex(7) !== null && list.itemAtIndex(7).activeFocus);
            const last = list.itemAtIndex(7);
            tryVerify(() => last.x + last.width <= list.contentX + list.width + 1);
            verify(list.contentX > 0);
            compare(last.Accessible.name, model[7].title);
            verify(last.Accessible.selected);
            keyClick(Qt.Key_Left);
            tryCompare(strip, "activeIndex", 6);
            tryVerify(() => list.itemAtIndex(6).activeFocus);
            keyClick(Qt.Key_Delete);
            compare(strip.closedIndex, 6);
            keyClick(Qt.Key_Home);
            tryCompare(strip, "activeIndex", 0);
            tryVerify(() => list.itemAtIndex(0).activeFocus);
            tryVerify(() => list.contentX <= 1);
            keyClick(Qt.Key_Tab);
            const close = findChild(strip, data.prefix + "TaskTabClose-0");
            tryCompare(close, "activeFocus", true);
            compare(close.Accessible.name, "关闭任务：" + model[0].title);
            keyClick(Qt.Key_Space);
            compare(strip.closedIndex, 0);
        }

        function test_rendersOneTabPerTask() {
            let list = findChild(tabs, "imageTaskTabList");
            verify(list !== null);
            compare(list.count, 2);
            verify(findChild(tabs, "imageTaskTab-0") !== null);
            verify(findChild(tabs, "imageTaskTab-1") !== null);
        }

        function test_clickingATabEmitsItsIndex() {
            activatedSpy.clear();
            const second = findChild(tabs, "imageTaskTab-1");
            verify(second !== null);
            mouseClick(second);
            compare(activatedSpy.count, 1);
            compare(activatedSpy.signalArguments[0][0], 1);
        }

        // UX-22: the rail puts task tabs next to the session commands and the A/B cards, so the
        // three clusters must answer the pointer the same way. The tabs used the heavier
        // controlHover (16 % white) while their neighbours use fluentHover (12 %), and a tab gave
        // no feedback at all while the button was held. Rest < hover < pressed, hover is the
        // shared flat-hover token, and the pressed step is the shared pressed token.
        function test_tabPointerStatesAreOrderedAndShared() {
            const tab = findChild(stateTabs, "imageTaskTab-1");
            verify(tab !== null);
            verify(Qt.colorEqual(tab.color, "transparent"));
            // A held button answers at once with the shared pressed token. The hover step is not
            // asserted here: qmltestrunner's synthetic pointer does not deliver hover-enter to a
            // ListView delegate reliably, and the hover token is pinned by the component itself.
            mousePress(tab, tab.width / 2, tab.height / 2, Qt.LeftButton);
            tryVerify(() => Qt.colorEqual(tab.color, Dvs.Theme.fluentPressed));
            mouseRelease(tab, tab.width / 2, tab.height / 2, Qt.LeftButton);
            // Releasing must leave the pressed step behind; whether the pointer is still over the
            // tab decides between hover and rest, so only "no longer pressed" is asserted.
            tryVerify(() => !Qt.colorEqual(tab.color, Dvs.Theme.fluentPressed));
            // The active tab keeps its own surface in every pointer state - a press must not
            // repaint the tab the user is already on.
            const active = findChild(stateTabs, "imageTaskTab-0");
            verify(active !== null);
            verify(Qt.colorEqual(active.color, Dvs.Theme.panelElevated));
            mousePress(active, active.width / 2, active.height / 2, Qt.LeftButton);
            verify(Qt.colorEqual(active.color, Dvs.Theme.panelElevated));
            mouseRelease(active, active.width / 2, active.height / 2, Qt.LeftButton);
            verify(Qt.colorEqual(active.color, Dvs.Theme.panelElevated));
            // Park the pointer where no tab of the main strip lives, so the later click cases start
            // from a resting strip.
            mouseMove(root, 1, 150);
        }
        function test_closeButtonDoesNotActivateTheTab() {
            activatedSpy.clear();
            closeSpy.clear();
            const closeButton = findChild(tabs, "imageTaskTabClose-1");
            verify(closeButton !== null);
            mouseClick(closeButton);
            compare(closeSpy.count, 1);
            compare(closeSpy.signalArguments[0][0], 1);
            compare(activatedSpy.count, 0);
        }

        // IMG-11: the middle button closes like a browser tab, and closing never activates.
        // The image and video strips share the route by design (CQ-04 tracks the file-level
        // merge); both are pinned here so the two cannot drift apart again.
        function test_middleClickClosesWithoutActivating() {
            activatedSpy.clear();
            closeSpy.clear();
            const second = findChild(tabs, "imageTaskTab-1");
            verify(second !== null);
            mouseClick(second, second.width / 2, second.height / 2, Qt.MiddleButton);
            compare(closeSpy.count, 1);
            compare(closeSpy.signalArguments[0][0], 1);
            compare(activatedSpy.count, 0);

            // A left click still activates and does not close.
            mouseClick(second, second.width / 2, second.height / 2, Qt.LeftButton);
            compare(activatedSpy.count, 1);
            compare(activatedSpy.signalArguments[0][0], 1);
            compare(closeSpy.count, 1);
        }

        function test_dirtyMarkerFollowsItsTab() {
            const dirtyOne = findChild(tabs, "imageTaskTabDirty-1");
            const dirtyZero = findChild(tabs, "imageTaskTabDirty-0");
            verify(dirtyOne !== null);
            verify(dirtyZero !== null);
            verify(dirtyOne.visible);
            verify(!dirtyZero.visible);
        }
    }
}
