pragma ComponentBehavior: Bound

import QtQuick
import "."

// The compact tier's overflow menu: every command the wide command panel shows, folded into
// one list. The workspace passes a single context object (its state plus the intents), so the
// menu cannot reach back into ImageWorkspace and stays testable on its own.
VcsMenu {
    id: menu

    required property var context

    menuWidth: 250

    VcsMenuItem {
        objectName: "imageCompactEditToggleItem"
        text: menu.context.editModeActive ? qsTr("返回查看") : (menu.context.hasEditSession || menu.context.editComparisonTask ? qsTr("继续编辑") : qsTr("编辑画面"))
        visible: menu.context.hasPrimary && menu.context.imageEdit !== null
        enabled: visible
        onTriggered: {
            if (menu.context.editModeActive)
                menu.context.finishImageEdit();
            else
                menu.context.beginImageEdit();
        }
    }
    VcsMenuSeparator {
        visible: menu.context.hasPrimary && menu.context.imageEdit !== null
    }
    VcsMenuItem {
        objectName: "imageCompactCompareEditItem"
        text: qsTr("与原图比较")
        visible: menu.context.hasEditSession
        onTriggered: menu.context.compareEditRequested()
    }
    VcsMenuItem {
        text: qsTr("放弃修改…")
        visible: menu.context.hasEditSession
        onTriggered: menu.context.requestDiscardEdit()
    }
    VcsMenuItem {
        objectName: "imageCompactOpenSingleItem"
        text: qsTr("打开图片…")
        onTriggered: menu.context.openImageRequested()
    }
    VcsMenuItem {
        text: qsTr("打开图片对…")
        onTriggered: menu.context.openPairRequested()
    }
    VcsMenuItem {
        text: qsTr("对比文件夹…")
        onTriggered: menu.context.compareFoldersRequested()
    }
    VcsMenuItem {
        text: qsTr("添加图片…")
        enabled: menu.context.hasPrimary && !menu.context.hasSecondary
        onTriggered: menu.context.addImageRequested()
    }
    VcsMenuSeparator {}
    VcsMenuItem {
        objectName: "imageCompactSwapItem"
        text: qsTr("对调 A/B")
        visible: menu.context.hasPair
        enabled: visible
        onTriggered: menu.context.swapSidesRequested()
    }
    VcsMenuItem {
        text: qsTr("替换 A…")
        visible: menu.context.hasPrimary
        enabled: menu.context.hasPrimary
        onTriggered: menu.context.replacePrimaryRequested()
    }
    VcsMenuItem {
        text: menu.context.hasSecondary ? qsTr("替换 B…") : qsTr("添加 B…")
        visible: menu.context.hasPrimary
        enabled: menu.context.hasPrimary
        onTriggered: menu.context.replaceSecondaryRequested()
    }
    VcsMenuItem {
        text: qsTr("关闭图片")
        enabled: menu.context.hasPrimary && menu.context.closeSideBlockedReason.length === 0
        onTriggered: {
            if (menu.context.closeSideBlockedReason.length > 0) {
                menu.context.showMarqueeNotice(menu.context.closeSideBlockedReason);
                return;
            }
            menu.context.closeSide(3);
            menu.context.closeSide(2);
        }
    }
    VcsMenuItem {
        text: menu.context.sidebarVisible ? qsTr("隐藏列表") : qsTr("显示列表")
        visible: menu.context.hasFolders
        onTriggered: menu.context.toggleSidebarRequested()
    }
    VcsMenuItem {
        objectName: "imageCompactInspectorItem"
        text: menu.context.imageInspectorOpen ? qsTr("隐藏检查器") : qsTr("显示检查器")
        // The edit session's parameter panel is not toggleable; this entry is the
        // viewing inspector only.
        visible: menu.context.hasPrimary && !menu.context.editModeActive
        enabled: visible
        onTriggered: {
            if (menu.context.reviewShell)
                menu.context.reviewShell.inspectorVisible = !menu.context.imageInspectorOpen;
        }
    }
    VcsMenuSeparator {}
    VcsMenuItem {
        text: qsTr("查看方式")
        VcsMenu {
            menuWidth: 200
            VcsRadioMenuItem {
                text: qsTr("RGBA")
                checked: menu.context.imageReview && menu.context.imageReview.viewMode === 0
                enabled: menu.context.hasPrimary
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.viewMode = 0;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("Alpha (A)")
                checked: menu.context.imageReview && menu.context.imageReview.viewMode === 1
                enabled: menu.context.hasPrimary
                onTriggered: {
                    if (menu.context.imageReview && menu.context.imageReview.viewMode === 1)
                        menu.context.imageReview.viewMode = 0;
                    else if (menu.context.imageReview)
                        menu.context.imageReview.viewMode = 1;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("忽略透明 (O)")
                checked: menu.context.imageReview && menu.context.imageReview.viewMode === 2
                enabled: menu.context.hasPrimary
                onTriggered: {
                    if (menu.context.imageReview && menu.context.imageReview.viewMode === 2)
                        menu.context.imageReview.viewMode = 0;
                    else if (menu.context.imageReview)
                        menu.context.imageReview.viewMode = 2;
                }
            }
        }
    }
    VcsMenuItem {
        text: qsTr("背景")
        VcsMenu {
            menuWidth: 200
            VcsRadioMenuItem {
                text: qsTr("深色")
                checked: menu.context.backgroundMode === 0
                enabled: menu.context.hasPrimary
                onTriggered: menu.context.setBackgroundMode(0)
            }
            VcsRadioMenuItem {
                text: qsTr("棋盘")
                checked: menu.context.backgroundMode === 1
                enabled: menu.context.hasPrimary
                onTriggered: menu.context.setBackgroundMode(1)
            }
            VcsRadioMenuItem {
                text: qsTr("黑色")
                checked: menu.context.backgroundMode === 2
                enabled: menu.context.hasPrimary
                onTriggered: menu.context.setBackgroundMode(2)
            }
            VcsRadioMenuItem {
                text: qsTr("白色")
                checked: menu.context.backgroundMode === 3
                enabled: menu.context.hasPrimary
                onTriggered: menu.context.setBackgroundMode(3)
            }
        }
    }
    // UX-13 S2: the diff modes fold here at the compact tier - the current mode stays
    // visible on each item's checked state.
    VcsRadioMenuItem {
        text: qsTr("绝对差异")
        visible: menu.context.hasPair
        checked: menu.context.compareMode === 2
        onTriggered: menu.context.modeButton(2)
    }
    VcsRadioMenuItem {
        text: qsTr("带符号差异")
        visible: menu.context.hasPair
        checked: menu.context.compareMode === 3
        onTriggered: menu.context.modeButton(3)
    }
    VcsRadioMenuItem {
        text: qsTr("高亮")
        visible: menu.context.hasPair
        checked: menu.context.compareMode === 4
        onTriggered: menu.context.modeButton(4)
    }
    VcsRadioMenuItem {
        text: qsTr("Alpha 差异")
        visible: menu.context.hasPair
        enabled: Boolean(menu.context.imageReview && (menu.context.imageReview.primaryHasAlpha || menu.context.imageReview.secondaryHasAlpha))
        checked: menu.context.compareMode === 6
        onTriggered: menu.context.modeButton(6)
    }
    VcsMenuItem {
        text: qsTr("差异增益")
        visible: menu.context.diffModeActive
        VcsMenu {
            menuWidth: 200
            VcsRadioMenuItem {
                text: qsTr("×1")
                checked: menu.context.imageReview && menu.context.imageReview.diffGain === 1
                enabled: Boolean(menu.context.imageReview)
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.diffGain = 1;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×2")
                checked: menu.context.imageReview && menu.context.imageReview.diffGain === 2
                enabled: Boolean(menu.context.imageReview)
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.diffGain = 2;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×4")
                checked: menu.context.imageReview && menu.context.imageReview.diffGain === 4
                enabled: Boolean(menu.context.imageReview)
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.diffGain = 4;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×8")
                checked: menu.context.imageReview && menu.context.imageReview.diffGain === 8
                enabled: Boolean(menu.context.imageReview)
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.diffGain = 8;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×16")
                checked: menu.context.imageReview && menu.context.imageReview.diffGain === 16
                enabled: Boolean(menu.context.imageReview)
                onTriggered: {
                    if (menu.context.imageReview)
                        menu.context.imageReview.diffGain = 16;
                }
            }
        }
    }
    VcsMenuSeparator {
        visible: menu.context.hasPrimary
    }
    VcsMenuItem {
        text: menu.context.alphaFilterEnabled ? qsTr("Alpha 过滤：开") : qsTr("Alpha 过滤：关")
        visible: menu.context.hasPrimary
        checkable: true
        checked: menu.context.alphaFilterEnabled
        // VcsMenuItem has no helpText surface; the codebase's menu-row description channel
        // is the Accessible attachment (same mapping VcsToolButton applies to its buttons).
        Accessible.description: qsTr("仅显示 A > T（严格大于）。阈值的滑杆与精确输入在大窗口的命令条上。")
        onTriggered: menu.context.setAlphaFilterEnabled(!menu.context.alphaFilterEnabled)
    }
    VcsMenuSeparator {
        visible: menu.context.editModeActive
    }
    VcsMenuItem {
        text: qsTr("撤销")
        visible: menu.context.editModeActive
        enabled: menu.context.imageEdit && menu.context.imageEdit.canUndo
        shortcutText: "Ctrl+Z"
        onTriggered: {
            if (menu.context.imageEdit)
                menu.context.imageEdit.undo();
        }
    }
    VcsMenuItem {
        text: qsTr("重做")
        visible: menu.context.editModeActive
        enabled: menu.context.imageEdit && menu.context.imageEdit.canRedo
        shortcutText: "Ctrl+Shift+Z / Ctrl+Y"
        onTriggered: {
            if (menu.context.imageEdit)
                menu.context.imageEdit.redo();
        }
    }
    VcsMenuItem {
        text: qsTr("缩放…")
        visible: menu.context.editModeActive
        onTriggered: menu.context.compactOpenScaleDialog()
    }
    VcsMenuItem {
        text: qsTr("填充画布…")
        visible: menu.context.editModeActive
        onTriggered: menu.context.compactOpenFillDialog()
    }
    VcsMenuItem {
        text: qsTr("旋转 / 翻转")
        visible: menu.context.editModeActive
        enabled: menu.context.imageEdit && !menu.context.imageEdit.strokeActive
        VcsMenu {
            menuWidth: 240
            VcsMenuItem {
                text: qsTr("水平镜像（左右）")
                onTriggered: menu.context.applyImageMirror(false)
            }
            VcsMenuItem {
                text: qsTr("垂直翻转（上下）")
                onTriggered: menu.context.applyImageMirror(true)
            }
            VcsMenuSeparator {}
            VcsMenuItem {
                text: qsTr("顺时针旋转 90°")
                onTriggered: menu.context.applyImageRotation(1)
            }
            VcsMenuItem {
                text: qsTr("逆时针旋转 90°")
                onTriggered: menu.context.applyImageRotation(-1)
            }
            VcsMenuItem {
                text: qsTr("旋转 180°")
                onTriggered: menu.context.applyImageRotation(2)
            }
        }
    }
}
