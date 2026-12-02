pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// One tab per video review task (docs/plans/video-task-tabs-design.md §6). Deliberately the
// same presentation-only shape as ImageTaskTabs.qml: the host owns the task records and the
// window owns the open/switch guards, so a stale strip can never destroy a task. It is a
// separate file rather than a parameterized shared component because the video titles carry
// their own state rules (restoring vs loading, host-generated pair titles, source-count
// badge, no dirty dot) and the objectNames must stay video-prefixed for the contract suite;
// keeping ImageTaskTabs.qml untouched guarantees zero image-side behaviour drift.
Item {
    id: root

    objectName: "videoTaskTabs"

    property var tabsModel: []
    property int activeIndex: -1
    property bool blocksGlobalMediaShortcuts: true

    signal tabActivated(int index)
    signal tabCloseRequested(int index)

    implicitHeight: 36

    function revealActiveTab() {
        if (root.activeIndex >= 0)
            tabList.positionViewAtIndex(root.activeIndex, ListView.Contain);
    }
    function navigateTo(index) {
        if (index < 0 || index >= root.tabsModel.length)
            return;
        root.tabActivated(index);
        Qt.callLater(() => {
            root.revealActiveTab();
            const item = tabList.itemAtIndex(root.activeIndex);
            if (item)
                item.forceActiveFocus(Qt.TabFocusReason);
        });
    }
    onActiveIndexChanged: Qt.callLater(revealActiveTab)
    onWidthChanged: Qt.callLater(revealActiveTab)
    onTabsModelChanged: Qt.callLater(revealActiveTab)

    Rectangle {
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
        }
        height: 1
        color: Theme.border
    }

    ListView {
        id: tabList

        objectName: "videoTaskTabList"
        anchors {
            left: parent.left
            right: parent.right
            top: parent.top
            bottom: parent.bottom
        }
        orientation: ListView.Horizontal
        spacing: Theme.spaceNone
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        model: root.tabsModel
        currentIndex: root.activeIndex
        ScrollBar.horizontal: ScrollBar {
            policy: ScrollBar.AsNeeded
            Accessible.name: qsTr("任务标签滚动")
        }

        delegate: Rectangle {
            id: tabItem

            required property var modelData
            required property int index
            property bool keepsTaskTabFocus: true
            activeFocusOnTab: index === root.activeIndex
            Accessible.role: Accessible.PageTab
            Accessible.name: String(modelData.title || "")
            Accessible.description: String(modelData.detail || modelData.title || "")
            Accessible.selected: index === root.activeIndex
            Accessible.focusable: true
            Accessible.onPressAction: root.navigateTo(index)
            border.width: activeFocus ? 2 : 0
            border.color: Theme.focus
            Keys.onPressed: event => {
                if (event.key === Qt.Key_Left)
                    root.navigateTo(Math.max(0, tabItem.index - 1));
                else if (event.key === Qt.Key_Right)
                    root.navigateTo(Math.min(root.tabsModel.length - 1, tabItem.index + 1));
                else if (event.key === Qt.Key_Home)
                    root.navigateTo(0);
                else if (event.key === Qt.Key_End)
                    root.navigateTo(root.tabsModel.length - 1);
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Space)
                    root.navigateTo(tabItem.index);
                else if (event.key === Qt.Key_Delete)
                    root.tabCloseRequested(tabItem.index);
                else
                    return;
                event.accepted = true;
            }

            objectName: "videoTaskTab-" + index
            width: Math.min(240, Math.max(160, tabLabel.implicitWidth + (tabBadge.visible ? tabBadge.width + 10 : 0) + 56))
            height: tabList.height
            // Task-tab shape (workspace redesign §3.3): light radius on the top corners, a
            // square bottom edge sitting on the strip's hairline, and the active underline.
            // The bottom patch re-covers the rounded corners with the same colour, so the
            // translucent hover fill stays one veil (no alpha stacking) while the foot reads
            // flat - one glance separates a task tab from any source chip.
            radius: Theme.radiusSubtle
            color: index === root.activeIndex ? Theme.panelElevated : (tabHoverArea.pressed ? Theme.fluentPressed : (tabHoverArea.containsMouse ? Theme.fluentHover : "transparent"))

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: tabItem.radius
                color: tabItem.color
            }

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: 2
                visible: tabItem.index === root.activeIndex
                color: Theme.accent
            }

            Rectangle {
                anchors {
                    right: parent.right
                    top: parent.top
                    bottom: parent.bottom
                }
                width: 1
                visible: tabItem.index < root.tabsModel.length - 1
                color: Theme.border
            }

            MouseArea {
                id: tabHoverArea

                anchors.fill: parent
                hoverEnabled: true
                // IMG-11: the middle button closes the tab like a browser tab - the same
                // route the image strip uses, and the same tab cap of 12 applies here. It
                // goes through tabCloseRequested like the × and Delete, so the host's
                // close guard still owns the decision.
                acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                onClicked: mouse => {
                    if (mouse.button === Qt.MiddleButton)
                        root.tabCloseRequested(tabItem.index);
                    else
                        root.tabActivated(tabItem.index);
                }
            }

            Text {
                id: tabLabel

                anchors {
                    left: parent.left
                    leftMargin: 12
                    right: (tabBadge.visible ? tabBadge.left : tabCloseArea.left)
                    rightMargin: 4
                    verticalCenter: parent.verticalCenter
                }
                // The host generates the title (§6): file name, "A ↔ B", "A + 2"; the strip
                // only replaces it with the two progress states, loading and restoring.
                text: tabItem.modelData.restoring ? qsTr("正在恢复…") : (tabItem.modelData.loading ? qsTr("正在打开…") : String(tabItem.modelData.title || ""))
                color: tabItem.index === root.activeIndex ? Theme.primaryText : Theme.mutedText
                font.pixelSize: Theme.fontSecondary
                elide: Text.ElideMiddle
                textFormat: Text.PlainText
                maximumLineCount: 1
                opacity: tabItem.modelData.loading || tabItem.modelData.restoring ? 0.7 : 1

                HoverHandler {
                    id: tabLabelHover
                }

                // The elided title stays inspectable: the host-generated title reads in full
                // on hover while the strip keeps its clipped width.
                VcsToolTip {
                    visible: (tabLabelHover.hovered || tabItem.activeFocus || tabCloseArea.activeFocus) && tabLabel.truncated && !tabItem.modelData.loading && !tabItem.modelData.restoring
                    text: String(tabItem.modelData.title || "")
                }
            }

            // Source-count badge marks a comparison task (§6); single videos show none.
            Rectangle {
                id: tabBadge

                objectName: "videoTaskTabBadge-" + tabItem.index
                visible: Boolean(tabItem.modelData.comparison)
                width: badgeText.implicitWidth + 10
                height: 16
                radius: Theme.radiusSmall
                color: Theme.controlHover
                anchors {
                    right: tabCloseArea.left
                    rightMargin: 6
                    verticalCenter: parent.verticalCenter
                }

                Text {
                    id: badgeText

                    anchors.centerIn: parent
                    text: String(tabItem.modelData.sourceCount || 0)
                    // The badge sits on the translucent hover veil, which lifts the ground to
                    // roughly #444-#4e: mutedText lands at 3.8-4.5:1 there. secondaryText keeps
                    // the source count above 4.5:1 on every surface the strip can sit on.
                    color: Theme.secondaryText
                    font.pixelSize: Theme.fontCaption
                }
            }

            Button {
                id: tabCloseArea
                property bool keepsTaskTabFocus: true
                activeFocusOnTab: tabItem.index === root.activeIndex
                Accessible.name: qsTr("关闭任务：%1").arg(String(tabItem.modelData.title || ""))
                onClicked: root.tabCloseRequested(tabItem.index)
                background: Rectangle {
                    color: tabCloseArea.hovered ? Theme.fluentHover : "transparent"
                    radius: Theme.radiusMicro
                    border.width: tabCloseArea.visualFocus ? 2 : 0
                    border.color: Theme.focus
                }

                objectName: "videoTaskTabClose-" + tabItem.index
                width: 24
                height: 24
                anchors {
                    right: parent.right
                    rightMargin: 4
                    verticalCenter: parent.verticalCenter
                }
                opacity: tabHoverArea.containsMouse || tabItem.index === root.activeIndex ? 1 : 0.45

                Text {
                    anchors.centerIn: parent
                    text: "\u2715"
                    color: tabCloseArea.hovered ? Theme.primaryText : Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                }
            }
        }
    }
}
