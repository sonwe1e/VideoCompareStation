# 界面布局与验证

[产品工作流](../product/visual-review.md)规定用户能力，[决策登记册](decision-register.md)记录待确认的样式取舍。
界面使用 `Theme.qml` / `VcsTheme.js` 的间距、圆角、字体、表面和交互状态。

## 工作区与空间约束

- `Main.qml` 经 `LayoutMetrics.fitWindowToScreen` 将 1440×900 首选尺寸和 960×640 最小尺寸钳制到
  当前屏幕传入的尺寸。`DesktopApplication` 另按屏幕可用几何确定窗口位置。使用小屏时可出现低于 960×640 的正式窗口。
- 视频与图片顶部各有任务标签和来源共用的一行，命令区紧随其后。紧凑时收缩来源卡并折叠次要命令。
  侧栏和检查器用画布剩余空间决定停靠或抽屉，常用入口、对比对和活动素材仍须可辨。
- 编辑态的工具和工作副本保持可见，参数面板或其抽屉入口必须可达。图片状态栏保留读数空间，悬停、缩放和
  切换淡化比例时画布位置保持稳定。极窄时的错误提示遵循 D-039 的可读性优先规则。
- 位置和尺寸由可用空间、可见项及独立测量推导。排版计算读回自身布局的 `x` 或 `width` 容易与紧凑档形成循环。
  由组件维护的 `objectName` 和几何绑定应留在组件，调用方经专门属性传入外部约束。

## 弹层和矮窗

长内容在可滚动容器内保留方向键、Home/End 和 PageUp/PageDown 路径。标题和关闭提示放在滚动区外。
每次打开时恢复滚动区焦点，Esc 和焦点归还按[键盘契约](keyboard-contract.md)处理。

Qt Quick Controls 的菜单以所属窗口高度约束 `implicitHeight`，给初始零尺寸设置安全下限。
从菜单锚点或菜单栏条目取高度会误把长菜单压到很矮。
检查重开后方向键滚动、滚到最后一项及首尾内容可达。弹层超过屏幕时用窄高窗口重现。

## 怎么验证

- 先拦住错误的等候条件。窗口尺寸稳定或像素读数改变之后，仍需跨过实际布局/渲染；一致的两次读数可能来自中间平台期。
  用布局状态、`waitForRendering` 或像素读回核对实际界面。
- 布局、主题和弹窗改动保留命中的样式/DPI 组合。命名组用 `-FullMatrix`，规则见[构建指南](../building.md#开发循环与完整验收)。
- `ui.MainQmlContractTests.ChromeGeometryAndScreenshotEvidence` 可通过 `DVS_REVIEW_EVIDENCE_DIR`
  将几何和截图写到本次指定的 `out/verification/` 子目录。对照前后图时固定实际客户区、DPR、素材和状态。
  截图、布局计数和像素值只覆盖实际运行的配置；自然启动、跨物理屏和主观可读性另验。
- 入口还有 `tst_layout_metrics.qml`、`CompactTierCollapsesSourceChipsIntoTheIdentityRail`、
  `FileSidebarKeepsFixedWidthAndYieldsToTheCanvasGuard`、`ShortcutHelpFitsAndScrollsOnAShortWindow`。
  新 QML 组件同步登记资源，主窗用例验证可实例化。
