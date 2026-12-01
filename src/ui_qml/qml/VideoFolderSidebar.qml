pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import "."

Rectangle {
    id: control

    required property var folderModel
    property string errorText: ""
    property bool showRecent: false
    property bool recentPageOpened: false
    property var fileActionState: null
    property string actionRevision: ""
    readonly property bool anyMenuOpen: fileMenu.visible
    signal contextOpenRequested(url fileUrl)
    signal compareRequested(url fileUrl)

    function openContextMenu(item, url, point, isImage) {
        if (!item || !item.enabled || !fileActionState)
            return false;
        fileMenu.returnFocusItem = null;
        const state = fileActionState(url);
        fileMenu.targetUrl = url;
        fileMenu.targetIsImage = Boolean(isImage);
        fileMenu.openReason = state.openReason;
        fileMenu.compareReason = state.compareReason;
        fileMenu.popup(control, item.mapToItem(control, point.x, point.y));
        return true;
    }

    function openKeyboardMenu(list) {
        const item = list.itemAtIndex(list.currentIndex);
        return item ? openContextMenu(item, item.contextUrl, Qt.point(0, item.height), item.contextIsImage) : false;
    }

    onAnchorRowChanged: {
        files.currentIndex = control.anchorRow;
        if (control.anchorRow >= 0)
            files.positionViewAtIndex(control.anchorRow, ListView.Contain);
    }
    onActionRevisionChanged: fileMenu.close()
    onShowRecentChanged: {
        if (showRecent)
            recentPageOpened = true;
        fileMenu.close();
    }
    onVisibleChanged: if (!visible)
        fileMenu.close()

    VcsMenu {
        id: fileMenu
        objectName: "videoFileContextMenu"
        property url targetUrl
        property bool targetIsImage: false
        property string openReason: ""
        property string compareReason: ""
        property Item returnFocusItem: null
        property string returnFocusRevision: ""
        property bool returnFocusRecent: false
        onClosed: {
            const target = returnFocusItem;
            returnFocusItem = null;
            if (target && target.visible && control.visible && returnFocusRecent === control.showRecent && returnFocusRevision === control.actionRevision)
                target.forceActiveFocus();
        }
        menuWidth: 300
        popupType: Popup.Item
        modal: true

        VcsMenuItem {
            objectName: "videoFileContextOpen"
            text: fileMenu.targetIsImage ? qsTr("在图片工作区打开") : qsTr("打开为新单视频任务")
            enabled: fileMenu.openReason.length === 0
            onTriggered: {
                fileMenu.returnFocusItem = null;
                control.contextOpenRequested(fileMenu.targetUrl);
            }
        }
        VcsMenuItem {
            objectName: "videoFileContextCompare"
            text: qsTr("加入当前视频对比…")
            enabled: fileMenu.compareReason.length === 0
            onTriggered: {
                fileMenu.returnFocusItem = null;
                control.compareRequested(fileMenu.targetUrl);
            }
        }
        VcsMenuItem {
            id: reasonItem
            objectName: "videoFileContextReason"
            visible: fileMenu.compareReason.length > 0 || fileMenu.openReason.length > 0
            implicitHeight: visible ? Math.max(35, contentItem.implicitHeight + 16) : 0
            enabled: false
            text: fileMenu.openReason.length > 0 ? fileMenu.openReason : fileMenu.compareReason
            contentItem: Text {
                text: reasonItem.text
                wrapMode: Text.Wrap
                color: Theme.mutedText
                font.pixelSize: Theme.fontSecondary
                verticalAlignment: Text.AlignVCenter
            }
        }
    }
    readonly property bool compact: height < 460
    // The compact tier hides the count row to protect the list height, so the header title carries
    // the same number instead, and it follows whichever list the panel is showing.
    readonly property int visibleItemCount: control.showRecent ? recentFiles.count : files.count
    readonly property int anchorRow: folderModel ? (folderModel.openPending ? folderModel.pendingRow : folderModel.currentRow) : -1
    signal chooseFolderRequested
    signal fileRequested(int row)
    signal recentFileRequested(int row)
    signal stepRequested(int delta)
    signal closeRequested

    objectName: "videoFolderSidebar"
    color: Theme.panel
    radius: Theme.radiusCard
    border.color: Theme.border
    clip: true

    // The rows are positioned with anchors and explicit heights, not a Column/Grid. A
    // positioner recomputes during the render loop's polish pass, so a sidebar that drops into
    // the compact tier kept the taller pre-resize row offsets until the next frame and left the
    // file list only 26 px. Anchors follow `compact` immediately, so the list gets the room the
    // current tier allows in the same frame as the height change.
    Item {
        id: header
        width: parent.width - 20
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.topMargin: 10
        readonly property int rowGap: control.compact ? 4 : 8

        // The close button anchors to the right and the title takes what remains, so the row
        // keeps working at any panel width instead of relying on a hardcoded width budget.
        Item {
            id: titleRow
            width: parent.width
            height: control.compact ? 30 : 34

            Text {
                anchors {
                    left: parent.left
                    right: sidebarCloseButton.left
                    rightMargin: 6
                    verticalCenter: parent.verticalCenter
                }
                objectName: "videoFolderTitle"
                // The compact tier hides the item-count row to keep the list usable, so the count
                // moves into the title instead of disappearing: the same information, no height.
                text: control.compact && control.visibleItemCount > 0 ? qsTr("文件与历史 · %1").arg(control.visibleItemCount) : qsTr("文件与历史")
                color: Theme.primaryText
                elide: Text.ElideRight
                font.bold: true
            }
            VcsToolButton {
                id: sidebarCloseButton

                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "×"
                helpText: qsTr("收起文件与历史侧栏")
                onClicked: control.closeRequested()
            }
        }
        // Hand-positioned 2x2 block: a Grid would carry its compact row height into its own
        // polish pass, which is exactly the stale geometry this header no longer tolerates.
        Item {
            id: actions
            objectName: "videoFolderActions"
            width: parent.width
            height: 2 * folderTab.height + Theme.spaceMicro
            anchors.top: titleRow.bottom
            anchors.topMargin: header.rowGap

            ReviewActionButton {
                id: folderTab
                width: (actions.width - Theme.spaceMicro) / 2
                height: control.compact ? 30 : 40
                anchors.left: parent.left
                anchors.top: parent.top
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                objectName: "videoFolderTab"
                text: qsTr("当前文件夹")
                checkable: true
                checked: !control.showRecent
                mirrorsState: true
                onClicked: control.showRecent = false
            }
            ReviewActionButton {
                width: folderTab.width
                height: folderTab.height
                anchors.left: folderTab.right
                anchors.leftMargin: Theme.spaceMicro
                anchors.top: parent.top
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                objectName: "videoRecentTab"
                text: qsTr("最近打开")
                checkable: true
                checked: control.showRecent
                mirrorsState: true
                onClicked: control.showRecent = true
            }
            ReviewActionButton {
                width: folderTab.width
                height: folderTab.height
                anchors.left: parent.left
                anchors.top: folderTab.bottom
                anchors.topMargin: Theme.spaceMicro
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                objectName: "videoFolderChooseButton"
                text: qsTr("选择文件夹…")
                onClicked: control.chooseFolderRequested()
            }
            ReviewActionButton {
                width: folderTab.width
                height: folderTab.height
                anchors.left: folderTab.right
                anchors.leftMargin: Theme.spaceMicro
                anchors.top: folderTab.bottom
                anchors.topMargin: Theme.spaceMicro
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                objectName: "videoFolderRefreshButton"
                text: qsTr("刷新")
                enabled: Boolean(control.folderModel && !control.folderModel.scanning && control.folderModel.folderUrl.toString().length > 0)
                onClicked: control.folderModel.refreshFolder()
            }
        }
        Text {
            id: folderPathRow
            width: parent.width
            anchors.top: actions.bottom
            anchors.topMargin: header.rowGap
            text: control.showRecent ? qsTr("最近打开") : (control.folderModel && control.folderModel.folderName.length > 0 ? control.folderModel.folderName : qsTr("请选择本地文件夹"))
            color: Theme.mutedText
            elide: Text.ElideMiddle
            ToolTip.visible: folderHover.hovered
            ToolTip.text: control.folderModel ? control.folderModel.folderPath : ""
            HoverHandler {
                id: folderHover
            }
        }
        Text {
            id: hintRow
            width: parent.width
            visible: !control.compact
            anchors.top: folderPathRow.bottom
            anchors.topMargin: header.rowGap
            elide: Text.ElideRight
            text: control.showRecent ? qsTr("%1 项 · 上限 50").arg(control.folderModel ? control.folderModel.recentFiles.length : 0) : (control.folderModel && control.folderModel.scanning ? qsTr("正在读取文件列表…") : qsTr("%1 个媒体文件 · 点击即打开").arg(control.folderModel ? control.folderModel.fileCount : 0))
            color: Theme.mutedText
            font.pixelSize: Theme.fontSecondary
        }
        // The last visible row decides the height, so the list's top edge follows the tier in
        // the same frame instead of waiting for a positioner pass.
        height: hintRow.visible ? hintRow.y + hintRow.height : folderPathRow.y + folderPathRow.height
    }

    ListView {
        id: files
        visible: !control.showRecent
        objectName: "videoFolderFileList"
        property bool blocksGlobalMediaShortcuts: true
        anchors.top: header.bottom
        anchors.topMargin: 10
        anchors.bottom: footer.top
        anchors.bottomMargin: 10
        anchors.left: parent.left
        anchors.right: parent.right
        // Match the header's 10 px inset so filenames never hug the panel's rounded border.
        anchors.leftMargin: 10
        anchors.rightMargin: 10
        clip: true
        model: control.folderModel
        currentIndex: control.anchorRow
        onHeightChanged: Qt.callLater(function () {
            if (files.currentIndex >= 0)
                files.positionViewAtIndex(files.currentIndex, ListView.Contain);
        })
        ScrollBar.vertical: VcsScrollBar {}
        delegate: ItemDelegate {
            id: row
            readonly property bool navigationTarget: files.activeFocus && ListView.isCurrentItem
            // Tab can focus a delegate directly; keep Enter and the keyboard menu on that file.
            onActiveFocusChanged: if (activeFocus)
                files.currentIndex = row.index
            required property int index
            required property string fileName
            required property url fileUrl
            required property bool fileIsImage
            readonly property url contextUrl: fileUrl
            readonly property bool contextIsImage: fileIsImage
            objectName: "videoFolderRow-" + index
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: eventPoint => {
                    files.currentIndex = row.index;
                    files.forceActiveFocus();
                    control.openContextMenu(row, row.contextUrl, eventPoint.position, row.contextIsImage);
                }
            }
            width: files.width
            height: 42
            text: fileName
            // The still-image chip marks the rows that open in the image workspace; video rows
            // (the common case) stay visually unchanged. Both get breathing room from the
            // panel border that the earlier zero-padding video rows lacked.
            leftPadding: fileIsImage ? 44 : 12
            highlighted: Boolean(control.folderModel && index === control.folderModel.currentRow)
            enabled: Boolean(control.folderModel && !control.folderModel.scanning)
            Rectangle {
                visible: row.fileIsImage
                width: 24
                height: 16
                radius: Theme.radiusTag
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                color: "transparent"
                border.width: 1
                border.color: Theme.border

                Text {
                    anchors.centerIn: parent
                    text: qsTr("图")
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontMicro
                }
            }
            background: Rectangle {
                radius: Theme.radiusSmall
                color: row.highlighted ? Theme.controlChecked : (row.hovered ? Theme.controlHover : "transparent")
                // The playing row keeps its fill; the keyboard target gets a separate outline.
                border.width: row.navigationTarget ? 1 : 0
                border.color: Theme.focus
            }
            // Reserve the action slot so hovering does not move or re-elide the filename.
            rightPadding: rowMenuButton.width + 12
            HoverHandler {
                id: rowActionHover
            }
            VcsToolButton {
                id: rowMenuButton
                objectName: "videoFolderRowMenu-" + row.index
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                text: "…"
                helpText: qsTr("打开文件；视频可加入当前对比")
                visible: rowActionHover.hovered || row.navigationTarget
                // Menu / Shift+F10 remain the row's keyboard entry points.
                focusPolicy: Qt.NoFocus
                activeFocusOnTab: false
                Accessible.ignored: !visible
                onClicked: {
                    files.currentIndex = row.index;
                    files.forceActiveFocus();
                    if (control.openContextMenu(row, row.contextUrl, Qt.point(0, row.height))) {
                        fileMenu.returnFocusItem = files;
                        fileMenu.returnFocusRevision = control.actionRevision;
                        fileMenu.returnFocusRecent = control.showRecent;
                    }
                }
            }
            ToolTip.visible: hovered && !rowMenuButton.hovered
            ToolTip.text: fileUrl.toString()
            onClicked: control.fileRequested(index)
            contentItem: Text {
                text: row.text
                elide: Text.ElideMiddle
                verticalAlignment: Text.AlignVCenter
                color: row.highlighted ? Theme.accentText : Theme.primaryText
                font.pixelSize: Theme.fontCompact
            }
        }
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                event.accepted = control.openKeyboardMenu(files);
            } else {
                event.accepted = false;
            }
        }
        Keys.onReturnPressed: {
            if (currentIndex >= 0)
                control.fileRequested(currentIndex);
        }
        Keys.onEnterPressed: {
            if (currentIndex >= 0)
                control.fileRequested(currentIndex);
        }
        Text {
            visible: Boolean(control.folderModel && !control.folderModel.scanning && control.folderModel.fileCount === 0)
            anchors.centerIn: parent
            text: qsTr("没有可浏览的媒体文件")
            color: Theme.mutedText
            font.pixelSize: Theme.fontSecondary
        }
    }

    ListView {
        id: recentFiles
        objectName: "videoRecentFileList"
        property bool blocksGlobalMediaShortcuts: true
        visible: control.showRecent
        anchors.fill: files
        clip: true
        // Hidden ListViews also build delegates. Load history on its first visit, then keep
        // its model attached so switching back preserves the keyboard target and scroll.
        model: control.recentPageOpened && control.folderModel ? control.folderModel.recentFiles : []
        ScrollBar.vertical: VcsScrollBar {}
        delegate: ItemDelegate {
            id: recentRow
            readonly property bool navigationTarget: recentFiles.activeFocus && ListView.isCurrentItem
            // Tab can focus a delegate directly; keep Enter and the keyboard menu on that file.
            onActiveFocusChanged: if (activeFocus)
                recentFiles.currentIndex = recentRow.index
            required property int index
            required property var modelData
            readonly property url contextUrl: modelData.fileUrl
            readonly property bool contextIsImage: Boolean(modelData.isImage)
            objectName: "videoRecentRow-" + index
            TapHandler {
                acceptedButtons: Qt.RightButton
                onTapped: eventPoint => {
                    recentFiles.currentIndex = recentRow.index;
                    recentFiles.forceActiveFocus();
                    control.openContextMenu(recentRow, recentRow.contextUrl, eventPoint.position, recentRow.contextIsImage);
                }
            }
            width: recentFiles.width
            height: 42
            text: modelData.fileName
            leftPadding: contextIsImage ? 44 : 12
            highlighted: Boolean(control.folderModel && index === control.folderModel.recentCurrentRow)
            Rectangle {
                visible: recentRow.contextIsImage
                width: 24
                height: 16
                radius: Theme.radiusTag
                anchors.left: parent.left
                anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                color: "transparent"
                border.width: 1
                border.color: Theme.border

                Text {
                    anchors.centerIn: parent
                    text: qsTr("图")
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontMicro
                }
            }
            background: Rectangle {
                radius: Theme.radiusSmall
                color: recentRow.highlighted ? Theme.controlChecked : (recentRow.hovered ? Theme.controlHover : "transparent")
                // The playing row keeps its fill; the keyboard target gets a separate outline.
                border.width: recentRow.navigationTarget ? 1 : 0
                border.color: Theme.focus
            }
            // Reserve the action slot so hovering does not move or re-elide the filename.
            rightPadding: recentRowMenuButton.width + 12
            HoverHandler {
                id: recentRowActionHover
            }
            VcsToolButton {
                id: recentRowMenuButton
                objectName: "videoRecentRowMenu-" + recentRow.index
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                width: 28
                height: 28
                text: "…"
                helpText: qsTr("打开文件；视频可加入当前对比")
                visible: recentRowActionHover.hovered || recentRow.navigationTarget
                // Menu / Shift+F10 remain the row's keyboard entry points.
                focusPolicy: Qt.NoFocus
                activeFocusOnTab: false
                Accessible.ignored: !visible
                onClicked: {
                    recentFiles.currentIndex = recentRow.index;
                    recentFiles.forceActiveFocus();
                    if (control.openContextMenu(recentRow, recentRow.contextUrl, Qt.point(0, recentRow.height))) {
                        fileMenu.returnFocusItem = recentFiles;
                        fileMenu.returnFocusRevision = control.actionRevision;
                        fileMenu.returnFocusRecent = control.showRecent;
                    }
                }
            }
            ToolTip.visible: hovered && !recentRowMenuButton.hovered
            ToolTip.text: modelData.fileUrl.toString()
            onClicked: control.recentFileRequested(index)
            contentItem: Text {
                text: recentRow.text
                elide: Text.ElideMiddle
                verticalAlignment: Text.AlignVCenter
                color: recentRow.highlighted ? Theme.accentText : Theme.primaryText
                font.pixelSize: Theme.fontCompact
            }
        }
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Menu || (event.key === Qt.Key_F10 && (event.modifiers & Qt.ShiftModifier))) {
                event.accepted = control.openKeyboardMenu(recentFiles);
            } else {
                event.accepted = false;
            }
        }
        Keys.onReturnPressed: {
            if (currentIndex >= 0)
                control.recentFileRequested(currentIndex);
        }
        Keys.onEnterPressed: {
            if (currentIndex >= 0)
                control.recentFileRequested(currentIndex);
        }
        Text {
            visible: recentFiles.count === 0
            anchors.centerIn: parent
            text: qsTr("成功打开的视频与图片会显示在这里")
            color: Theme.mutedText
            font.pixelSize: Theme.fontSecondary
        }
    }

    Column {
        id: footer
        width: parent.width - 20
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 10
        spacing: control.compact ? 4 : 8
        Text {
            width: parent.width
            visible: control.errorText.length > 0
            text: control.errorText
            wrapMode: Text.Wrap
            maximumLineCount: control.compact ? 2 : 4
            elide: Text.ElideRight
            color: Theme.errorText
            font.pixelSize: Theme.fontSecondary
        }
        Text {
            visible: Boolean(control.folderModel && control.folderModel.openPending)
            text: qsTr("正在打开所选文件…")
            color: Theme.mutedText
            font.pixelSize: Theme.fontSecondary
        }
        Text {
            width: parent.width
            text: qsTr("点击打开；图片进入图片工作区；… 或右键查看操作")
            wrapMode: Text.Wrap
            color: Theme.mutedText
            font.pixelSize: Theme.fontSecondary
        }
        Row {
            visible: !control.showRecent
            width: parent.width
            spacing: 6

            ReviewActionButton {
                width: (parent.width - parent.spacing) / 2
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                implicitHeight: control.compact ? 30 : 40
                objectName: "videoFolderPrevious"
                text: qsTr("上一项")
                enabled: Boolean(control.folderModel && !control.folderModel.scanning && control.anchorRow > 0)
                onClicked: control.stepRequested(-1)
            }
            ReviewActionButton {
                width: (parent.width - parent.spacing) / 2
                leftPadding: Theme.spaceMicro
                rightPadding: Theme.spaceMicro
                implicitHeight: control.compact ? 30 : 40
                objectName: "videoFolderNext"
                text: qsTr("下一项")
                enabled: Boolean(control.folderModel && !control.folderModel.scanning && control.folderModel.fileCount > 0 && control.anchorRow < control.folderModel.fileCount - 1)
                onClicked: control.stepRequested(1)
            }
        }
    }
}
