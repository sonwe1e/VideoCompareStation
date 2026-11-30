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
        text: context.editModeActive ? qsTr("返回查看") : (context.hasEditSession || context.editComparisonTask ? qsTr("继续编辑") : qsTr("编辑画面"))
        visible: context.hasPrimary && context.imageEdit !== null
        enabled: visible
        onTriggered: {
            if (context.editModeActive)
                context.finishImageEdit();
            else
                context.beginImageEdit();
        }
    }
    VcsMenuSeparator {
        visible: context.hasPrimary && context.imageEdit !== null
    }
    VcsMenuItem {
        objectName: "imageCompactCompareEditItem"
        text: qsTr("与原图比较")
        visible: context.hasEditSession
        onTriggered: context.compareEditRequested()
    }
    VcsMenuItem {
        text: qsTr("放弃修改…")
        visible: context.hasEditSession
        onTriggered: context.requestDiscardEdit()
    }
    VcsMenuItem {
        objectName: "imageCompactOpenSingleItem"
        text: qsTr("打开图片…")
        onTriggered: context.openImageRequested()
    }
    VcsMenuItem {
        text: qsTr("打开图片对…")
        onTriggered: context.openPairRequested()
    }
    VcsMenuItem {
        text: qsTr("对比文件夹…")
        onTriggered: context.compareFoldersRequested()
    }
    VcsMenuItem {
        text: qsTr("添加图片…")
        enabled: context.hasPrimary && !context.hasSecondary
        onTriggered: context.addImageRequested()
    }
    VcsMenuSeparator {}
    VcsMenuItem {
        objectName: "imageCompactSwapItem"
        text: qsTr("对调 A/B")
        visible: context.hasPair
        enabled: visible
        onTriggered: context.swapSidesRequested()
    }
    VcsMenuItem {
        text: qsTr("替换 A…")
        visible: context.hasPrimary
        enabled: context.hasPrimary
        onTriggered: context.replacePrimaryRequested()
    }
    VcsMenuItem {
        text: context.hasSecondary ? qsTr("替换 B…") : qsTr("添加 B…")
        visible: context.hasPrimary
        enabled: context.hasPrimary
        onTriggered: context.replaceSecondaryRequested()
    }
    VcsMenuItem {
        text: qsTr("关闭图片")
        enabled: context.hasPrimary && context.closeSideBlockedReason.length === 0
        onTriggered: {
            if (context.closeSideBlockedReason.length > 0) {
                context.showMarqueeNotice(context.closeSideBlockedReason);
                return;
            }
            context.closeSide(3);
            context.closeSide(2);
        }
    }
    VcsMenuItem {
        text: context.sidebarVisible ? qsTr("隐藏列表") : qsTr("显示列表")
        visible: context.hasFolders
        onTriggered: context.toggleSidebarRequested()
    }
    VcsMenuItem {
        objectName: "imageCompactInspectorItem"
        text: context.imageInspectorOpen ? qsTr("隐藏检查器") : qsTr("显示检查器")
        // The edit session's parameter panel is not toggleable; this entry is the
        // viewing inspector only.
        visible: context.hasPrimary && !context.editModeActive
        enabled: visible
        onTriggered: {
            if (context.reviewShell)
                context.reviewShell.inspectorVisible = !context.imageInspectorOpen;
        }
    }
    VcsMenuSeparator {}
    VcsMenuItem {
        text: qsTr("查看方式")
        VcsMenu {
            menuWidth: 200
            VcsRadioMenuItem {
                text: qsTr("RGBA")
                checked: context.imageReview && context.imageReview.viewMode === 0
                enabled: context.hasPrimary
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.viewMode = 0;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("Alpha (A)")
                checked: context.imageReview && context.imageReview.viewMode === 1
                enabled: context.hasPrimary
                onTriggered: {
                    if (context.imageReview && context.imageReview.viewMode === 1)
                        context.imageReview.viewMode = 0;
                    else if (context.imageReview)
                        context.imageReview.viewMode = 1;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("忽略透明 (O)")
                checked: context.imageReview && context.imageReview.viewMode === 2
                enabled: context.hasPrimary
                onTriggered: {
                    if (context.imageReview && context.imageReview.viewMode === 2)
                        context.imageReview.viewMode = 0;
                    else if (context.imageReview)
                        context.imageReview.viewMode = 2;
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
                checked: context.backgroundMode === 0
                enabled: context.hasPrimary
                onTriggered: context.setBackgroundMode(0)
            }
            VcsRadioMenuItem {
                text: qsTr("棋盘")
                checked: context.backgroundMode === 1
                enabled: context.hasPrimary
                onTriggered: context.setBackgroundMode(1)
            }
            VcsRadioMenuItem {
                text: qsTr("黑色")
                checked: context.backgroundMode === 2
                enabled: context.hasPrimary
                onTriggered: context.setBackgroundMode(2)
            }
            VcsRadioMenuItem {
                text: qsTr("白色")
                checked: context.backgroundMode === 3
                enabled: context.hasPrimary
                onTriggered: context.setBackgroundMode(3)
            }
        }
    }
    // UX-13 S2: the diff modes fold here at the compact tier - the current mode stays
    // visible on each item's checked state.
    VcsRadioMenuItem {
        text: qsTr("绝对差异")
        visible: context.hasPair
        checked: context.compareMode === 2
        onTriggered: context.modeButton(2)
    }
    VcsRadioMenuItem {
        text: qsTr("带符号差异")
        visible: context.hasPair
        checked: context.compareMode === 3
        onTriggered: context.modeButton(3)
    }
    VcsRadioMenuItem {
        text: qsTr("高亮")
        visible: context.hasPair
        checked: context.compareMode === 4
        onTriggered: context.modeButton(4)
    }
    VcsRadioMenuItem {
        text: qsTr("Alpha 差异")
        visible: context.hasPair
        enabled: Boolean(context.imageReview && (context.imageReview.primaryHasAlpha || context.imageReview.secondaryHasAlpha))
        checked: context.compareMode === 6
        onTriggered: context.modeButton(6)
    }
    VcsMenuItem {
        text: qsTr("差异增益")
        visible: context.diffModeActive
        VcsMenu {
            menuWidth: 200
            VcsRadioMenuItem {
                text: qsTr("×1")
                checked: context.imageReview && context.imageReview.diffGain === 1
                enabled: Boolean(context.imageReview)
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.diffGain = 1;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×2")
                checked: context.imageReview && context.imageReview.diffGain === 2
                enabled: Boolean(context.imageReview)
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.diffGain = 2;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×4")
                checked: context.imageReview && context.imageReview.diffGain === 4
                enabled: Boolean(context.imageReview)
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.diffGain = 4;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×8")
                checked: context.imageReview && context.imageReview.diffGain === 8
                enabled: Boolean(context.imageReview)
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.diffGain = 8;
                }
            }
            VcsRadioMenuItem {
                text: qsTr("×16")
                checked: context.imageReview && context.imageReview.diffGain === 16
                enabled: Boolean(context.imageReview)
                onTriggered: {
                    if (context.imageReview)
                        context.imageReview.diffGain = 16;
                }
            }
        }
    }
    VcsMenuSeparator {
        visible: context.hasPrimary
    }
    VcsMenuItem {
        text: context.alphaFilterEnabled ? qsTr("Alpha 过滤：开") : qsTr("Alpha 过滤：关")
        visible: context.hasPrimary
        checkable: true
        checked: context.alphaFilterEnabled
        // VcsMenuItem has no helpText surface; the codebase's menu-row description channel
        // is the Accessible attachment (same mapping VcsToolButton applies to its buttons).
        Accessible.description: qsTr("仅显示 A > T（严格大于）。阈值的滑杆与精确输入在大窗口的命令条上。")
        onTriggered: context.setAlphaFilterEnabled(!context.alphaFilterEnabled)
    }
    VcsMenuSeparator {
        visible: context.editModeActive
    }
    VcsMenuItem {
        text: qsTr("撤销")
        visible: context.editModeActive
        enabled: context.imageEdit && context.imageEdit.canUndo
        shortcutText: "Ctrl+Z"
        onTriggered: {
            if (context.imageEdit)
                context.imageEdit.undo();
        }
    }
    VcsMenuItem {
        text: qsTr("重做")
        visible: context.editModeActive
        enabled: context.imageEdit && context.imageEdit.canRedo
        shortcutText: "Ctrl+Shift+Z / Ctrl+Y"
        onTriggered: {
            if (context.imageEdit)
                context.imageEdit.redo();
        }
    }
    VcsMenuItem {
        text: qsTr("缩放…")
        visible: context.editModeActive
        onTriggered: context.compactOpenScaleDialog()
    }
    VcsMenuItem {
        text: qsTr("填充画布…")
        visible: context.editModeActive
        onTriggered: context.compactOpenFillDialog()
    }
    VcsMenuItem {
        text: qsTr("旋转 / 翻转")
        visible: context.editModeActive
        enabled: context.imageEdit && !context.imageEdit.strokeActive
        VcsMenu {
            menuWidth: 240
            VcsMenuItem {
                text: qsTr("水平镜像（左右）")
                onTriggered: context.applyImageMirror(false)
            }
            VcsMenuItem {
                text: qsTr("垂直翻转（上下）")
                onTriggered: context.applyImageMirror(true)
            }
            VcsMenuSeparator {}
            VcsMenuItem {
                text: qsTr("顺时针旋转 90°")
                onTriggered: context.applyImageRotation(1)
            }
            VcsMenuItem {
                text: qsTr("逆时针旋转 90°")
                onTriggered: context.applyImageRotation(-1)
            }
            VcsMenuItem {
                text: qsTr("旋转 180°")
                onTriggered: context.applyImageRotation(2)
            }
        }
    }
}
