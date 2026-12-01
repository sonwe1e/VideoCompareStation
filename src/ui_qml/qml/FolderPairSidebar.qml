pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

// Folder-comparison sidebar: lists same-named image pairs from two selected folders.
// Rows present on both sides open as a compare pair; single-sided rows are listed but
// disabled so missing files stay visible. Navigation buttons plus the model's row list
// give the "next pair / previous pair" flow of a folder diff tool.
Rectangle {
    id: control

    required property var pairModel
    required property bool hasFolders

    signal pairSelected(int row)
    signal changeFoldersRequested

    objectName: "folderPairSidebar"
    color: Theme.panel
    border.color: Theme.border
    border.width: 1

    readonly property int currentRow: {
        if (!pairModel)
            return -1;
        const row = Number(pairModel.currentPair);
        return row >= 0 ? row : -1;
    }

    // Null-safe projections of the model's QString properties: a model that has not
    // exposed them yet (isolated harness mocks, a model mid-reset) yields undefined,
    // and reading `.length` on undefined or assigning it into a QString property is a
    // runtime error, not an empty value. Bindings read these instead of the raw values.
    readonly property string leftFolderPathText: pairModel && pairModel.leftFolderPath !== undefined ? String(pairModel.leftFolderPath) : ""
    readonly property string rightFolderPathText: pairModel && pairModel.rightFolderPath !== undefined ? String(pairModel.rightFolderPath) : ""
    readonly property string modelErrorText: pairModel && pairModel.errorText !== undefined ? String(pairModel.errorText) : ""

    // Keyboard cursor. It is deliberately separate from currentRow: that one follows the
    // pair the canvas actually committed, while this one only says where Return would go.
    // -1 means the list does not hold focus (or the user cleared the cursor with Escape).
    property int navigationRow: -1

    // Return/Enter/Space on a row: a complete row opens its pair, a one-sided row opens the
    // side that exists - the same two verbs the pointer row offers.
    function activateRow(row) {
        if (!pairModel || row < 0 || row >= pairModel.pairCount)
            return;
        const urls = pairModel.pairUrlsAt(row);
        if (urls && urls.hasBoth)
            selectRow(row);
        else
            openMissingSide(row);
    }

    onNavigationRowChanged: {
        if (navigationRow >= 0)
            pairList.positionViewAtIndex(navigationRow, ListView.Contain);
    }

    function selectRow(row) {
        if (!pairModel || row < 0 || row >= pairModel.pairCount)
            return;
        // The model advances currentPair only when the pair actually committed, so a failed
        // open keeps the previous selection locked to the still-displayed canvas pair.
        if (!pairModel.openPairAt(row))
            return;
        pairSelected(row);
    }

    // T6: a single-sided row opens the side that exists, so a missing file can be
    // inspected without a file explorer. Same commit protocol as selectRow.
    function openMissingSide(row) {
        if (!pairModel || row < 0 || row >= pairModel.pairCount)
            return false;
        if (!pairModel.openSingleSideAt(row))
            return false;
        pairSelected(row);
        return true;
    }

    function stepPair(delta) {
        if (!pairModel)
            return;
        const row = pairModel.stepCompleteRow(delta);
        if (row >= 0)
            selectRow(row);
    }

    function stepFirst() {
        if (!pairModel)
            return;
        const row = pairModel.firstCompleteRow();
        if (row >= 0)
            selectRow(row);
    }

    function stepLast() {
        if (!pairModel || pairModel.pairCount === 0)
            return;
        for (let i = pairModel.pairCount - 1; i >= 0; --i) {
            const urls = pairModel.pairUrlsAt(i);
            if (urls && urls.hasBoth) {
                selectRow(i);
                return;
            }
        }
    }

    // The bands butt exactly: a Column's default spacing is 0, so no literal is needed.
    Column {
        anchors.fill: parent

        // Header: folder names plus a change action.
        Rectangle {
            id: sidebarHeader

            objectName: "folderPairSidebarHeader"
            width: parent.width
            height: headerColumn.implicitHeight + 20
            color: Theme.raisedPanel

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    bottom: parent.bottom
                }
                height: 1
                color: Theme.border
            }

            Column {
                id: headerColumn

                spacing: 6
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                    margins: 10
                }

                Text {
                    width: parent.width
                    text: qsTr("文件夹对比")
                    color: Theme.primaryText
                    font.pixelSize: Theme.fontCompact
                    font.weight: Font.DemiBold
                }

                // T6: the pairing rule and its outcome counts. "已配对" only means the
                // names match on both sides — it never claims the contents are equal.
                Text {
                    objectName: "folderPairRuleLabel"
                    width: parent.width
                    visible: control.hasFolders
                    text: control.pairModel ? qsTr("同名配对（大小写不敏感）") : ""
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                }

                // T6: pairing outcome counts. "已配对" only means the names match on both
                // sides — it never claims the contents are equal.
                Text {
                    objectName: "folderPairCountsLabel"
                    width: parent.width
                    visible: control.hasFolders
                    text: control.pairModel ? qsTr("完整 %1 · 缺失 %2 · 大小写冲突 %3").arg(control.pairModel.completeCount).arg(control.pairModel.missingCount).arg(control.pairModel.conflictCount) : ""
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideRight
                }

                Text {
                    objectName: "folderPairLeftName"
                    width: parent.width
                    visible: control.hasFolders
                    text: control.pairModel ? "%1 · %2".arg(qsTr("A")).arg(control.pairModel.leftFolderName) : ""
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideMiddle

                    HoverHandler {
                        id: leftFolderHover
                    }

                    VcsToolTip {
                        visible: leftFolderHover.hovered && control.leftFolderPathText.length > 0
                        text: control.leftFolderPathText
                    }
                }

                Text {
                    objectName: "folderPairRightName"
                    width: parent.width
                    visible: control.hasFolders
                    text: control.pairModel ? "%1 · %2".arg(qsTr("B")).arg(control.pairModel.rightFolderName) : ""
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontCaption
                    elide: Text.ElideMiddle

                    HoverHandler {
                        id: rightFolderHover
                    }

                    VcsToolTip {
                        visible: rightFolderHover.hovered && control.rightFolderPathText.length > 0
                        text: control.rightFolderPathText
                    }
                }

                ReviewActionButton {
                    objectName: "folderPairChangeButton"
                    width: parent.width
                    implicitHeight: 28
                    leftPadding: 8
                    rightPadding: 8
                    text: qsTr("更换文件夹…")
                    onClicked: control.changeFoldersRequested()
                }
            }
        }

        // Pair list.
        Rectangle {
            objectName: "folderPairListChrome"
            width: parent.width
            height: parent.height - sidebarHeader.height - footerBar.height
            color: "transparent"

            ScrollView {
                id: pairScroll

                objectName: "folderPairScroll"
                anchors.fill: parent
                clip: true
                ScrollBar.vertical: VcsScrollBar {}

                ListView {
                    id: pairList

                    objectName: "folderPairList"
                    anchors.fill: parent
                    model: control.pairModel
                    boundsBehavior: Flickable.StopAtBounds
                    // Arrows drive the sidebar's own cursor; the committed row drives the
                    // highlight, so the view must never rewrite currentIndex itself.
                    keyNavigationEnabled: false
                    activeFocusOnTab: true
                    Accessible.role: Accessible.List
                    Accessible.name: qsTr("配对列表")
                    // T6: the committed selection drives currentIndex so the highlighted row
                    // and the auto-scroll below stay on the pair the canvas actually shows.
                    currentIndex: control.currentRow
                    // Keyboard stepping through a long folder keeps the selected row visible.
                    onCurrentIndexChanged: {
                        if (pairList.currentIndex >= 0)
                            pairList.positionViewAtIndex(pairList.currentIndex, ListView.Contain);
                    }
                    onActiveFocusChanged: {
                        if (activeFocus) {
                            control.navigationRow = Math.max(0, control.currentRow);
                            if (control.navigationRow >= count)
                                control.navigationRow = count - 1;
                        } else {
                            control.navigationRow = -1;
                        }
                    }
                    Keys.onPressed: event => {
                        const last = count - 1;
                        if (last < 0) {
                            event.accepted = false;
                        } else if (event.key === Qt.Key_Down) {
                            control.navigationRow = Math.min(last, Math.max(0, control.navigationRow) + 1);
                            event.accepted = true;
                        } else if (event.key === Qt.Key_Up) {
                            control.navigationRow = Math.max(0, Math.max(0, control.navigationRow) - 1);
                            event.accepted = true;
                        } else if (event.key === Qt.Key_Home) {
                            control.navigationRow = 0;
                            event.accepted = true;
                        } else if (event.key === Qt.Key_End) {
                            control.navigationRow = last;
                            event.accepted = true;
                        } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Space) {
                            control.activateRow(control.navigationRow);
                            event.accepted = true;
                        } else if (event.key === Qt.Key_Escape) {
                            control.navigationRow = -1;
                            event.accepted = true;
                        } else {
                            event.accepted = false;
                        }
                    }

                    delegate: Rectangle {
                        id: pairRow

                        required property int index
                        required property string fileName
                        required property bool hasLeft
                        required property bool hasRight
                        required property bool hasBoth
                        required property bool caseConflict
                        required property string caseConflictDetail

                        // Keyboard target: the ring shows only while the list holds focus, so
                        // the committed-row fill and the cursor never argue.
                        readonly property bool navigationTarget: pairList.activeFocus && pairRow.index === control.navigationRow

                        Accessible.role: Accessible.ListItem
                        Accessible.name: pairRow.hasBoth ? pairRow.fileName : pairRow.fileName + " · " + (pairRow.hasLeft ? qsTr("仅 A") : qsTr("仅 B"))
                        Accessible.selected: pairRow.index === control.currentRow
                        Accessible.focusable: true
                        Accessible.onPressAction: control.activateRow(pairRow.index)

                        objectName: "folderPairRow-" + index
                        width: pairList.width
                        height: 34
                        radius: Theme.radiusSubtle
                        color: pairRow.hasBoth ? (pairRow.index === control.currentRow ? Theme.controlChecked : (rowHover.hovered ? Theme.fluentHover : "transparent")) : "transparent"
                        opacity: pairRow.hasBoth ? 1.0 : 0.55

                        Motion {
                            id: motion
                        }

                        Behavior on color {
                            ColorAnimation {
                                easing.type: motion.settle
                                duration: motion.duration(Theme.animationFast)
                            }
                        }

                        Rectangle {
                            visible: pairRow.index === control.currentRow
                            width: 3
                            height: 16
                            radius: 1.5
                            color: Theme.accent
                            anchors {
                                left: parent.left
                                leftMargin: 2
                                verticalCenter: parent.verticalCenter
                            }
                        }

                        Rectangle {
                            id: statusDot

                            objectName: "folderPairDot-" + pairRow.index
                            width: 8
                            height: 8
                            radius: Theme.radiusMicro
                            color: pairRow.hasBoth ? Theme.success : Theme.warning
                            anchors {
                                left: parent.left
                                leftMargin: 10
                                verticalCenter: parent.verticalCenter
                            }
                        }

                        // The first visible right-aligned badge's left edge, or the row's right
                        // edge when the row carries none. The elided name ends before it: a fixed
                        // reserve painted long dataset names underneath the badge.
                        readonly property real nextBadgeLeft: {
                            const marks = [];

                            if (conflictMark.visible)
                                marks.push(conflictMark.x);
                            if (missingLabel.visible)
                                marks.push(missingLabel.x);

                            return marks.length > 0 ? Math.min.apply(null, marks) : pairRow.width;
                        }

                        Text {
                            objectName: "folderPairName-" + pairRow.index
                            width: Math.max(0, pairRow.nextBadgeLeft - (statusDot.width + 18) - 8)
                            anchors {
                                left: statusDot.right
                                leftMargin: 8
                                verticalCenter: parent.verticalCenter
                            }
                            text: pairRow.fileName
                            color: pairRow.hasBoth ? Theme.primaryText : Theme.mutedText
                            font.pixelSize: Theme.fontSecondary
                            elide: Text.ElideMiddle
                        }

                        // T6: an explicit marker for names that fold to the same key on one
                        // side, so an ambiguous pairing is listed instead of silently chosen.
                        Text {
                            id: conflictMark

                            objectName: "folderPairConflictMark-" + pairRow.index
                            visible: pairRow.caseConflict
                            anchors {
                                right: parent.right
                                rightMargin: pairRow.hasBoth ? 34 : 44
                                verticalCenter: parent.verticalCenter
                            }
                            text: "⚠"
                            color: Theme.warning
                            font.pixelSize: Theme.fontSecondary

                            HoverHandler {
                                id: conflictHover
                            }

                            VcsToolTip {
                                visible: conflictHover.hovered && pairRow.caseConflictDetail.length > 0
                                text: pairRow.caseConflictDetail
                            }
                        }

                        Text {
                            id: missingLabel

                            objectName: "folderPairMissingLabel-" + pairRow.index
                            visible: !pairRow.hasBoth
                            anchors {
                                right: parent.right
                                rightMargin: 10
                                verticalCenter: parent.verticalCenter
                            }
                            text: pairRow.hasLeft ? qsTr("仅 A") : qsTr("仅 B")
                            color: Theme.mutedText
                            font.pixelSize: Theme.fontCaption
                        }

                        HoverHandler {
                            id: rowHover
                        }

                        VcsToolTip {
                            visible: rowHover.hovered
                            text: pairRow.hasBoth ? pairRow.fileName : qsTr("查看存在的一侧：%1").arg(pairRow.fileName)
                        }

                        Rectangle {
                            objectName: "folderPairRowFocus-" + pairRow.index
                            anchors.fill: parent
                            radius: pairRow.radius
                            color: "transparent"
                            border.width: pairRow.navigationTarget ? 2 : 0
                            border.color: Theme.focus
                        }

                        MouseArea {
                            anchors.fill: parent
                            onClicked: {
                                if (pairRow.hasBoth)
                                    control.selectRow(pairRow.index);
                                else
                                    control.openMissingSide(pairRow.index);
                            }
                        }
                    }

                    Text {
                        anchors.centerIn: parent
                        visible: control.pairModel && control.pairModel.pairCount === 0
                        text: control.modelErrorText.length > 0 ? control.modelErrorText : qsTr("没有可对比的图片。")
                        color: Theme.mutedText
                        font.pixelSize: Theme.fontSecondary
                    }
                }
            }
        }

        // Footer: previous / index / next navigation.
        Rectangle {
            id: footerBar

            objectName: "folderPairFooter"
            width: parent.width
            height: 46
            color: Theme.raisedPanel

            Rectangle {
                anchors {
                    left: parent.left
                    right: parent.right
                    top: parent.top
                }
                height: 1
                color: Theme.border
            }

            Row {
                spacing: 6
                anchors {
                    horizontalCenter: parent.horizontalCenter
                    verticalCenter: parent.verticalCenter
                }

                ReviewActionButton {
                    objectName: "folderPairPreviousButton"
                    implicitHeight: 28
                    implicitWidth: 72
                    leftPadding: 6
                    rightPadding: 6
                    text: qsTr("◀ 上一对")
                    enabled: control.pairModel && control.pairModel.pairCount > 0
                    onClicked: control.stepPair(-1)
                }

                Text {
                    objectName: "folderPairPositionLabel"
                    anchors.verticalCenter: parent.verticalCenter
                    text: {
                        if (!control.pairModel || control.pairModel.pairCount === 0)
                            return "0/0";
                        const base = "%1/%2".arg(control.currentRow >= 0 ? control.currentRow + 1 : 0).arg(control.pairModel.pairCount);
                        return control.pairModel.openPending ? qsTr("%1 打开中…").arg(base) : base;
                    }
                    color: Theme.primaryText
                    font.pixelSize: Theme.fontSecondary
                }

                ReviewActionButton {
                    objectName: "folderPairNextButton"
                    implicitHeight: 28
                    implicitWidth: 72
                    leftPadding: 6
                    rightPadding: 6
                    text: qsTr("下一对 ▶")
                    enabled: control.pairModel && control.pairModel.pairCount > 0
                    onClicked: control.stepPair(1)
                }
            }
        }
    }
}
