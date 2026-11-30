# 矮窗口审计清单

任何涉及布局、弹窗、菜单、帮助或滚动容器的改动，在提交前用这份清单过一遍。
它来自两处已修的真实缺陷（帮助表格、长菜单），用来避免“大窗口下看不见”的问题再次漏出。

## 1. 先确定边界尺寸

- 生产窗口的最小尺寸由 `Main.qml` 的 `LayoutMetrics.fitWindowToScreen(..., 960, 640)` 决定：**960×640**。
- 比这更矮的窗口在正式产品里不可达；测试里若要覆盖，必须在用例内显式 `setMinimumHeight(0)`，并注明“只改测试窗口”。
- 结论：只有内容高度超过约 **590 px** 的弹层才会在正式窗口里溢出；低于该值的属于防御性加固。

## 2. 逐项检查

| 检查 | 判据 |
|---|---|
| 弹层是否有滚动容器 | `Popup` / `Dialog` 不会自动裁剪内容；裸 `Column` 超出屏幕即不可达。需要 `Flickable` + `ScrollBar`。 |
| 滚动容器是否可键盘操作 | 容器 `focus: true`、`activeFocusOnTab: true`，并绑定方向键/PageUp/PageDown/Home/End。 |
| Esc 是否仍能关闭 | 滚动容器的 `Keys` 处理器不能吞掉 Esc；关闭策略仍由弹层负责。 |
| 标题是否随内容滚走 | 标题、关闭提示等固定信息放在滚动区外，滚动区只包内容。 |
| 焦点是否只在首次创建时设置 | `Component.onCompleted` 只执行一次；弹层关闭再打开时，首次设置的焦点不会重来。把焦点交给滚动容器的逻辑同时挂到 `onOpened` 上，并在用例里验证“关闭→重开→方向键仍然滚动”。 |
| 菜单高度封顶写在哪里 | `QQuickMenu` 打开时用 `implicitHeight` 赋值 `height`（命令式赋值会替换普通 `height` 绑定），所以封顶必须落在 `implicitHeight` 上。 |
| 封顶用谁的高度 | 用 `parent.Window.window.height`，不要用 `parent.height`：菜单的 parent 是菜单栏条目或 `createObject` 的锚点（约 30 px），读它会把每个菜单压到 160 px 下限（第二十五批修复的回归）。嵌套子菜单的窗口是父菜单窗口，只有子菜单高于父菜单时才会被封顶，且仍可滚动。 |
| 封顶是否有下限 | 布局早期 `parent.height == 0` 时，`parent.height - N` 会算出负尺寸并卡死弹窗尺寸协商；加 `Math.max(下限, ...)`。 |
| 样式的内容列表是否可滚 | Qt Quick Controls 的 Menu 内容项是 `ListView`，只有内容高度大于弹层高度时 `interactive` 才为真；封顶后才生效。 |

## 3. 验证方式

- 合同用例固定窗口尺寸（例如 900×400 / 900×520），断言：
  - 弹层高度 ≤ 窗口高度 − 边距；
  - `contentHeight > height`；
  - End 到底、Home 回顶、方向键步长符合约定；
  - 固定标题在滚动前后 scene 坐标不变。
- 负向控制：去掉封顶或滚动容器，用例必须变红（帮助表格：`640 vs 620`；菜单：`465 vs 390`）。

## 4. 测量纪律（来自台账更正）

- 统计组件耦合前先确认**组件体边界**；按行号区间统计会把实例区算进去（曾把 3 次误记为 233 次）。
- `Measure-Object -Line` 只数非空行；文件真实行数用 `(Get-Content).Count`。
- 新 QML 文件必须登记进 `dvs_ui_qml_resources.qrc`：产品与契约套件从 `qrc:/qml` 加载，漏登记时 QML 测试全绿而契约套件报 “not a type”。

## 5. 已知结论

- 帮助表格：已加滚动 + 固定标题（第十、十七批）。
- 长菜单：已按 `implicitHeight` 封顶（第十一批）；生产最小窗口下菜单（约 465 px）本来就不会溢出，该修复属于防御性加固。
- 读表族（`ReadoutGroup/ReadoutField/SourceReadout/DeltaField`）依赖同文件兄弟 id，暂不抽离。
