# 改进候选清单

本会话把可验证的缺陷清空后，剩余工作都需要业主决策或真实机器。下面按“投入 / 风险 / 验证方式”
列出候选线程，供选择；没有授权前不动工。排序是建议，不是承诺。

## 1. 拆分 `Main.qml`（7052 行）

- 现状（第八十六批盘点）：顶层块已只剩 6 个 `Loader`（输入对话框、侧栏、图片工作区、导出对话框）
  和 5 个覆盖层（检查器遮罩、通知栈、恢复药丸、沉浸唤醒条、拖放遮罩），外加菜单与快捷键接线。
  面板型的大块已经抽完，剩下的主体是外壳绑定逻辑本身。
- 目标：把菜单、快捷键、拖放接线拆成独立组件，降低维护成本。
- 验证：完整 `-TestGroup Ui`（747 项）+ `ui.MainQmlContractTests` 全量；逐条对照 objectName。
- 风险：高。外壳接线是全应用的中心，回归面最大；且剩下的拆分需要先设计好 API，而不是简单搬移。
- 外部条件：无。建议作为独立线程。

## 2. J/K/L 穿梭键

- 目标：与主流播放器一致的倒放/暂停/快进手势。
- 改动面：`Main.qml` 的快捷键表、帮助表、键盘契约文档。
- 验证：`ui.MainQmlContractTests` 的快捷键用例 + 新增一条按下 J/K/L 的行为用例。
- 风险：低，但属于**新增快捷键**——按“只完善现有功能”的原则需要业主点头。

## 3. 时间线缩略图覆盖与质量

- 目标：拖动时更早出现可辨认的画面，减少空白格。
- 改动面：`MetricTimelineLane.qml` / 缩略图调度（`src/application`）。
- 验证：需要真实媒体与 D3D11 的播放器基准（本会话无此环境）。
- 风险：中。涉及异步缩略图请求的时序。
- 外部条件：有媒体文件的真机。

## 4. DS-03 高对比语义色（A/B）

- 现状：22/147 键已映射，语义色（A/B、差异）刻意保留。
- 选择：A 保持现状并补文档，B 让语义色也跟随系统高对比。
- 验证：需要真实 Windows 高对比主题截图对比；本会话无法提供。
- 外部条件：业主决策 + 真机。

## 5. A11Y-01 读屏器走查

- 现状：控件都有 `Accessible.name/description`，时间线把帧号暴露给读屏器。
- 验证：NVDA/Narrator 实机走查一遍主流程；本会话无法提供。
- 外部条件：真实读屏器环境。

## 6. BP-01 套件时长

- 现状：全量合同套件 ~576–588 s 串行；`RUN_SERIAL` 的 UI 用例是刻意设计。
- 实测（第七十四批）：`-TestGroup Ui -TestJobs 3` 747 项 **674.95 s**，比 `-TestJobs 2` 的 668.07 s
  还慢。时长由 `RUN_SERIAL` 用例主导，提高并行度没有收益，默认 2 是正确的。
- 可做（收益有限）：只在有人抱怨等待时再缩短单个 UI 用例；不要调并行度。

## 7. 启动延迟剖析（已结案，第八十二批）

- 结论：**检查器不是启动成本**，不要为它改布局。实测把 `TabbedInspector` 整个换成同几何的
  `Item`（保留 id、visible=false）后，warm 启动 1840 / 1844 ms，与带检查器的 1745 / 1732 ms
  相同（差异在噪声内）。1286 行的构建成本可以忽略，1.7 s 在别处（QML 引擎/样式/字体初始化与首帧）。
- 已排除：外壳注册（`DVS_DISABLE_SHELL_REGISTRATION=1` 无变化）、GPU 后端
  （`QSG_RHI_BACKEND=software` 无变化）、检查器构建（本批）。
- 现状记录：`--startup-check` 14–52 ms；GUI 首帧 warm ≈ 1.74 s（冷启动 ≈ 4.1 s）。
- 下一步只应在有 profiler 的环境里做；在没有证据前不要再尝试懒加载布局。

- 现状：`CompareStationCli --startup-check` 14–52 ms（核心服务很快），但 GUI 进程从启动到
  `MainWindowHandle` 非零 warm ≈ 1.74 s（三次：4123 / 1745 / 1732 ms，首次含冷缓存）。
- 已排除：**外壳注册**（`DVS_DISABLE_SHELL_REGISTRATION=1` 时 1744 / 2355 / 1723 ms，与默认
  1855 / 1744 / 1733 ms 无差别）与 **GPU 初始化**（`QSG_RHI_BACKEND=software` 1889 / 1768 / 1751 ms，
  d3d11 1731 / 1770 / 1759 ms，同样无差别）。
- 剩余：QML 场景构建与首帧。已确认 `TabbedInspector`（1286 行 + 子组件）是**急切实例化**的
  直接子项（`id: alignmentBar`），默认隐藏却仍参与构建；把它改成 `Loader` 是最大的候选收益。
  阻碍：`alignmentBar` 的 id 被布局数学引用（改成 `alignmentBar.item` 会在加载前变 null），
  且合同用例按 objectName 直接寻址检查器条目，需要先加载再断言。收益要先量化，改动需要完整
  视觉回归，因此留给独立线程。
- 精确清单（第七十八批）：`Main.qml` 里 `alignmentBar` 共 7 处引用——132/133 行的
  `inspectorDocked`/`drawerMode` 读 `alignmentBar.visible`（装载前必须仍可知，应由会话状态或
  Loader 的 visible 提供），5970–5973 的锚点、6063 的右侧锚点、6560 的抽屉锚点、6723 的
  `stageRight` 读 `left`/`top`/`bottom`/`x`。改成 `Loader` 时这些目标换成 Loader 本身即可，
  Loader 始终存在，不会出现 null。
- 收益前提已确认（第七十九批）：`ReviewShellController.h` 的 `inspectorVisible_ = false`，
  检查器默认隐藏，所以它那 1286 行在启动时是纯成本。
- 仍未做：`TabbedInspector` 根节点没有锚点，几何全部在 `Main.qml` 的实例上（anchors 顶/右/底、
  `width: root.clampedInspectorWidth`、`visible: !imageWorkspaceActive && chromeVisible &&
  inspectorOpen && sourceCount > 0`、`z: 20`）。改成 Loader 时这些必须整体搬到 Loader，item 只
  `anchors.fill: parent`，否则 topMargin 会叠加；这类布局改动必须配数值几何回归，而本会话没有
  图像审查能力，因此留给有截图/真机验证的线程。
- 收益存疑（第八十批）：1286 行大约只创建几百个 item，按 Qt Quick 的对象创建成本估算可能只有
  几十毫秒；1.7 s 更可能来自 QML 引擎/样式/字体初始化与首帧。**先用 profiler 确认占比，再决定
  是否值得改布局**——否则就是为未证实的收益承担布局风险。
- 风险：中；验证：同一测量脚本三次取中位数，且不回归 `ui`/`Playback` 组。

## 8. 其他已记录、暂不行动的事项

- 音频/字幕：超出当前产品范围。
- 视觉细节：无图像能力的模型无法做像素级审查；现有证据是数值/行为断言与渲染后的几何检查。
