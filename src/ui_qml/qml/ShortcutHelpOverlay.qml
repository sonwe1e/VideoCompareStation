pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "."

Popup {
    id: control

    property bool playerPreset: false
    property bool imagePreset: false

    // Keyboard rows for the video presets are generated from ReviewShortcuts' own binding
    // table (helpKeys/helpLabel declared next to each Shortcut), so the help cannot drift
    // from the bindings. workspaceEntries carries the Main-owned global actions the same
    // way; only the mouse verbs stay static tails.
    property var mediaEntries: []
    property var workspaceEntries: []

    // The shortcut table is built on first open rather than at startup: modal help is opened
    // rarely, and its label tree is part of the instantiation bill otherwise. contentReady
    // keeps the table resident afterwards so repeated opens are immediate.
    property bool contentReady: false
    // The row list, registered by the table when it is created. Reopening the popup has to
    // put focus back on it; Component.onCompleted only runs once.
    property var scrollItem: null

    readonly property var staticVideoTails: [[qsTr("Shift+拖动"), qsTr("框选局部并放大")], [qsTr("框选区域按钮 / Alt+拖动"), qsTr("框选比较 ROI 区域")], [qsTr("双击"), qsTr("切换 100% 真实尺寸 / 适应窗口")], [qsTr("滚轮"), qsTr("以光标位置为中心缩放")], [qsTr("时间线滚轮"), qsTr("Ctrl+滚轮 缩放时间轴；缩放后滚轮平移；未缩放时逐帧（Shift 五帧）")], [qsTr("Ctrl+G"), qsTr("跳到指定帧或时间码（帧号 / HH:MM:SS:FF，回车跳转）")], [qsTr("右键"), qsTr("查看器命令")]]

    readonly property var shortcutModel: {
        if (control.imagePreset) {
            return [[qsTr("A"), qsTr("切换 Alpha 灰度通道独立显示")], [qsTr("O"), qsTr("切换 RGB 忽略透明度模式")], [qsTr("空格 / T"), qsTr("单图 A/B 模式切换 A / B")], [qsTr("点击画面"), qsTr("单图 A/B 模式切换 A / B")], [qsTr("点击 A / B 标签"), qsTr("直接选择该侧素材")], [qsTr("右键 A / B 标签"), qsTr("关闭此侧素材")], [qsTr("W"), qsTr("分割线模式：左右 / 上下 切换分割方向")], [qsTr("Alt+方向键"), qsTr("分割线模式：微调分割线位置（Shift+Alt 加大步长）")], [qsTr("`（按住）/ Shift+`"), qsTr("差异 / 淡化下按住直看 A / B 原图，松开恢复")], [qsTr("复制颜色 ▾"), qsTr("复制探针样本的 RGB / RGBA / Hex")], [qsTr("数值：整数码值 / 归一化浮点"), qsTr("只改显示与复制格式，不改像素与统计")], [qsTr("Alpha 过滤"), qsTr("仅显示 A > T；未通过区域显示中性棋盘格")], [qsTr("P"), qsTr("浮动取样 简洁 / 详细 切换")], [qsTr("Z"), qsTr("100% 真实尺寸 ↔ 适应窗口")], [qsTr("Ctrl+Z"), qsTr("撤销")], [qsTr("Ctrl+Shift+Z / Ctrl+Y"), qsTr("重做")], [qsTr("Enter / Esc"), qsTr("编辑选区：Enter 应用，Esc 取消")], [qsTr("方向键"), qsTr("放大后平移画面；整幅可见时切换上一对 / 下一对图片")], [qsTr("PageUp / PageDown"), qsTr("放大后切换上一对 / 下一对图片")], [qsTr("Home / End"), qsTr("第一对 / 最后一对图片")], [qsTr("对调 A/B"), qsTr("交换两侧槽位方向（不改变配对身份）")], [qsTr("换图…"), qsTr("只替换 A 或只替换 B，另一侧保持不变")], [qsTr("Shift+拖动"), qsTr("框选局部并同步放大 A/B")], [qsTr("双击"), qsTr("切换 100% 真实尺寸 / 适应窗口")], [qsTr("滚轮"), qsTr("以光标位置为中心缩放")], [qsTr("拖动 / 中键"), qsTr("平移视口画布")], [qsTr("H"), qsTr("隐藏界面")], [qsTr("F11"), qsTr("全屏；再按 H 隐藏控件（干净全屏）")], [qsTr("?"), qsTr("本帮助")]].concat(control.workspaceEntries);
        }
        // mediaEntries rows are [keycaps, label, playerLabel, presetMask]: -1 shows in both
        // video presets, 1 in the player preset only; playerLabel retells rows whose meaning
        // differs between the presets.
        const rows = [];
        for (let i = 0; i < control.mediaEntries.length; ++i) {
            const entry = control.mediaEntries[i];
            if (entry.length < 4 || entry[3] === 1 && !control.playerPreset)
                continue;
            rows.push([entry[0], control.playerPreset ? entry[2] : entry[1]]);
        }
        return rows.concat(control.workspaceEntries).concat(control.staticVideoTails);
    }

    objectName: "shortcutHelpOverlay"
    parent: Overlay.overlay
    anchors.centerIn: Overlay.overlay
    width: Math.min(560, parent.width - 48)
    // Keep the whole popup inside the overlay: a short window scrolls the table instead of
    // pushing its last rows past the screen edge.
    height: Math.min(implicitHeight, parent ? parent.height - 24 : implicitHeight)
    modal: true
    dim: true
    focus: true
    padding: 22
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    onOpened: {
        control.contentReady = true;
        // On the first open the table is created after this; it focuses itself on completion.
        // On a reopen the table already exists, so hand it the keyboard here.
        if (control.scrollItem)
            Qt.callLater(() => control.scrollItem.forceActiveFocus());
    }

    // Opaque like every other popup surface, so dimmed footage never bleeds through the text.
    background: Rectangle {
        color: Theme.menu
        radius: Theme.radiusCard
        border.width: 1
        border.color: Theme.menuBorder
    }

    contentItem: Loader {
        active: control.opened || control.contentReady

        sourceComponent: shortcutTable
    }

    Component {
        id: shortcutTable

        // The table used to be a bare Column, so a window shorter than the table pushed the
        // last rows past the screen edge with no way to reach them. The rows now scroll inside
        // the overlay's height while the title row stays put, so "Esc 关闭" is always readable.
        Column {
            id: shortcutShell

            spacing: 14

            Item {
                id: shortcutHeader

                width: parent.width
                height: shortcutTitle.implicitHeight

                Label {
                    id: shortcutTitle

                    objectName: "shortcutHelpTitle"
                    text: qsTr("键盘快捷键")
                    color: Theme.primaryText
                    font.pixelSize: Theme.fontOverlayTitle
                    font.weight: Font.DemiBold
                }
                Label {
                    objectName: "shortcutHelpDismissHint"
                    text: qsTr("Esc / ? 关闭")
                    color: Theme.mutedText
                    font.pixelSize: Theme.fontSecondary
                    anchors {
                        right: parent.right
                        verticalCenter: parent.verticalCenter
                    }
                }
            }
            Label {
                id: shortcutSubtitle

                text: control.imagePreset ? qsTr("图像与透明度检查快捷键") : (control.playerPreset ? qsTr("播放器快捷键") : qsTr("逐帧检查快捷键"))
                color: Theme.accentText
                font.pixelSize: Theme.fontSecondary
                font.weight: Font.DemiBold
            }
            Flickable {
                id: shortcutScroll

                objectName: "shortcutHelpScroll"
                width: parent.width
                // The rows get whatever the overlay leaves after the fixed header; the popup's
                // own height cap then matches this implicit height.
                implicitHeight: {
                    const available = control.parent ? control.parent.height - 24 - control.topPadding - control.bottomPadding : shortcutColumn.implicitHeight;
                    const header = shortcutHeader.height + shortcutSubtitle.height + shortcutShell.spacing * 2;
                    return Math.min(shortcutColumn.implicitHeight, Math.max(120, available - header));
                }
                contentWidth: width
                contentHeight: shortcutColumn.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                focus: true
                activeFocusOnTab: true
                ScrollBar.vertical: VcsScrollBar {}

                Component.onCompleted: {
                    control.scrollItem = shortcutScroll;
                    shortcutScroll.forceActiveFocus();
                }

                Keys.onPressed: event => {
                    const page = Math.max(40, shortcutScroll.height - 40);
                    const maximum = Math.max(0, shortcutScroll.contentHeight - shortcutScroll.height);
                    if (event.key === Qt.Key_Down) {
                        shortcutScroll.contentY = Math.min(maximum, shortcutScroll.contentY + 32);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Up) {
                        shortcutScroll.contentY = Math.max(0, shortcutScroll.contentY - 32);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_PageDown) {
                        shortcutScroll.contentY = Math.min(maximum, shortcutScroll.contentY + page);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_PageUp) {
                        shortcutScroll.contentY = Math.max(0, shortcutScroll.contentY - page);
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Home) {
                        shortcutScroll.contentY = 0;
                        event.accepted = true;
                    } else if (event.key === Qt.Key_End) {
                        shortcutScroll.contentY = maximum;
                        event.accepted = true;
                    } else if (event.key === Qt.Key_Question) {
                        // The same key that opens the help closes it, so "?" is a real toggle.
                        control.close();
                        event.accepted = true;
                    }
                }

                Column {
                    id: shortcutColumn

                    width: parent.width
                    spacing: 8

                    GridLayout {
                        width: parent.width
                        columns: 2
                        columnSpacing: 22
                        rowSpacing: 8

                        Repeater {
                            model: control.shortcutModel

                            delegate: RowLayout {
                                id: shortcutRow
                                required property var modelData
                                Layout.columnSpan: 2
                                Layout.fillWidth: true
                                spacing: 12

                                // Keys sit left-aligned in a fixed column as keycaps sized to their
                                // text, so descriptions start on one edge and short keys stay compact.
                                Item {
                                    Layout.preferredWidth: 150
                                    implicitHeight: 24

                                    Rectangle {
                                        width: Math.min(parent.width, keyLabel.implicitWidth + 16)
                                        height: parent.height
                                        radius: Theme.radiusSmall
                                        color: Theme.keycap
                                        border.width: 1
                                        border.color: Theme.keycapBorder

                                        Label {
                                            id: keyLabel

                                            anchors.centerIn: parent
                                            text: String(shortcutRow.modelData[0])
                                            color: Theme.primaryText
                                            font.pixelSize: Theme.fontSecondary
                                            font.weight: Font.DemiBold
                                        }
                                    }
                                }

                                Label {
                                    Layout.fillWidth: true
                                    text: String(shortcutRow.modelData[1])
                                    color: Theme.secondaryText
                                    font.pixelSize: Theme.fontCompact
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
