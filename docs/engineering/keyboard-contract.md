# 键盘与焦点契约

这份文档把“按键归谁”的规则集中写下来。第五批改动后 `ui.player_osc` 有两条旧断言红了 45 轮
（第五十一批才发现），根因就是规则只存在于代码注释和零散用例里。改共享输入行为前先读这里。

## 1. Space 的唯一含义

- **视频侧**：Space 恒为全局播放/暂停。传输芯片（`RangeChip`、连续播放分段）只在 **Enter/Return**
  激活；焦点在芯片上时 Space 转发 `playbackRequested()`，不改变芯片自己的状态。
- **图片侧**：没有播放动词，Space 激活当前控件是正确语义（淡化带、侧栏行、图片页签、检查器页签、
  时间线泳道等）。
- **标签栏**：`VideoTaskTabs` / `ImageTaskTabs` 用 Space 激活标签，符合 ARIA 标签惯例，不属于播放动词。

## 2. Tab 链

- 图标传输按钮（首帧/步进/播放/末帧）`activeFocusOnTab: false`：它们是指针与全局快捷键的目标，
  留在 Tab 链会让 Space 变成“再执行一次上个命令”。
- `RangeChip`、连续播放分段、命令条按钮是 Tab 站点，激活只认 Enter/Return。
- 图片工作区的身份芯片、模式芯片、编辑工具栏、检查器页签保留在 Tab 链（各自有焦点环）。

## 3. 弹层与焦点归还

- `Popup` 打开时焦点进入内容；关闭后焦点回到触发者或工作区根（菜单关闭、芯片关闭菜单、帮助关闭
  都是这条规则）。
- 帮助浮层：`?` 打开/关闭、Esc 关闭、方向键 32 px、PageUp/PageDown 翻页、Home/End 到顶/底；
  标题行固定，只有条目滚动。
- 菜单：Up/Down 导航并滚动，Esc 关闭，关闭后焦点归还；高度按**窗口**封顶（不是父项高度）。

### 指针动词（第五十八批审计）

帮助表里的鼠标动词与实际实现逐项核对，两个工作区保持一致：

| 手势 | 行为 |
|---|---|
| 双击 | 原生尺寸 ↔ 适应窗口（视频与图片同一规则；视频侧 ROI 激活时双击清空 ROI；全屏只走 F11） |
| 滚轮 | 以光标为中心缩放；时间线滚轮 Ctrl+滚轮缩放、未缩放时逐帧（Shift 五帧） |
| 拖拽 / 中键 | 平移视口画布 |
| Shift+拖拽 | 框选局部并同步放大 A/B |
| Alt+拖拽 / 框选区域按钮 | 框选比较 ROI |
| 右键 | 查看器命令；图片侧 A/B 标签右键关闭该侧 |

### Escape 审计（第五十七批）

全仓 `Key_Escape` / `CloseOnEscape` 逐项核对：ClipExport、DropConfirmation、FileAssociation、ImageEditDialogs、
SampleExport、ShortcutHelp、ToolbarCombo、Main 的弹层都声明 `CloseOnEscape`；菜单用 Qt 默认的
`CloseOnEscape`；图片工作区的 Esc 关闭窄窗详情、取消裁剪，侧栏 Esc 清空键盘游标。
**唯一例外**是 `IssueNoteDialog`（`NoAutoClose` + 字段内 Esc = “留空记录”），这是刻意设计，已在文件头注释说明。

## 4. 断言在哪里

| 规则 | 用例 |
|---|---|
| Space 全局、芯片 Enter 激活 | `ui.MainQmlContractTests.SpaceStaysTheGlobalVerbWhileATransportChipHasFocus`、`ui.player_osc` |
| 传输按钮不在 Tab 链 | `ui.player_osc::test_transport_buttons_are_out_of_the_tab_chain` |
| 帮助滚动/关闭/开关 | `ui.MainQmlContractTests.ShortcutHelpFitsAndScrollsOnAShortWindow` |
| 组件级焦点与意图 | `ui.ExtractedComponents`、`ui.CompactMoreMenu` |
| 图片工作区键盘 | `ui.ImageWorkspaceManual` |

## 5. 改共享输入契约时

- 跑 `-TestGroup Ui`（747 项）而不是只跑 `ui.MainQmlContractTests`；后者不含独立 QML 套件。
- 同时检查代码注释里“与 X 同规则”的说法是否仍然成立（连续分段曾这样声明，但 X 早已改了）。
