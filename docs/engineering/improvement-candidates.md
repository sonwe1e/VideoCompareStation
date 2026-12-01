# 改进候选清单

缺陷 backlog 目前为空（本会话又清掉一批：写操作覆盖审查素材的四处保护、图片文件夹自然序、
恢复药丸 0 宽度、配对行徽标重叠；证据见 `visual-review-backlog.md` 第六十九至八十三批）。
下面按“投入 / 风险 / 验证方式”列出剩余线程，供选择；没有授权前不动工。排序是建议，不是承诺。

## 1. 拆分 `Main.qml`（6890 行）

- 现状（第八十三批盘点）：本轮已经把三块**被动浮层**抽完——拖放遮罩 `WorkspaceDropOverlay`、
  瞬态通知通道 `NotificationStack`（四个面板）、演示模式恢复药丸 `ChromeRestorePill`，各自带
  组件级契约（含 DPI 矩阵）。顶层现在只剩 `Loader`（输入对话框、侧栏、图片工作区、导出对话框）、
  内联的沉浸唤醒条（27 行，判定为不值得抽）、检查器遮罩，以及菜单/快捷键/拖放接线本身。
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

## 7. 启动延迟剖析（已结案，维持现状）

- 结论：**检查器不是启动成本**，不要为它改布局。实测把 `TabbedInspector` 整个换成同几何的
  `Item`（保留 id、visible=false）后，warm 启动 1840 / 1844 ms，与带检查器的 1745 / 1732 ms
  相同（差异在噪声内）。1286 行的构建成本可以忽略，1.7 s 在别处（QML 引擎/样式/字体初始化与首帧）。
- 已排除：外壳注册（`DVS_DISABLE_SHELL_REGISTRATION=1` 无变化）、GPU 后端
  （`QSG_RHI_BACKEND=software` 无变化）、检查器构建（本批）。
- 现状记录：`CompareStationCli --startup-check` 14–52 ms；GUI 首帧 warm ≈ 1.74 s
  （三次 4123 / 1745 / 1732 ms，首次含冷缓存；冷启动 ≈ 4.1 s）。
- 下一步只应在有 profiler 的环境里做；在没有证据前不要再尝试懒加载布局。

## 8. 性能门禁：正式 profile 复跑与软件解码策略（需要业主决策）

- 素材**已可一键置备**（第八十二、八十三批）：`tools/testing/generate-performance-fixtures.ps1`
  生成 60/120 的 a/b/c、rot90 与 diff 配对，自检并写清单；本机已按 300 s 置备到 `out/performance`
  （八个文件、24 项自检、CLI 探测帧数精确、diff 契约哈希与文件一致）。
- 待决策一：是否跑一次正式 `run-performance-gate.ps1` profile（如 `1080p60-2source`，约 5 分钟
  可见窗口）。跑完才能把「门禁在本机通过」从推断变成事实。
- 待决策二：门禁通过条件里有 `!allHardware → 失败`，因此**软件解码运行永远 `passed=false`**
  （且 `failure` 字段为空，容易误读）。已有一次软件解码端到端实测（第七十九批：0 丢帧、
  speed_ratio 0.9992、解码 4.17 ms），但那是**证据运行**而非门禁通过。若要纳入门禁，需要决定
  是放宽断言还是为软件路径单开一套门槛。
- 验证：`DVS_BENCHMARK_SUMMARY` 与 `DVS_PERFORMANCE_RESULT` JSON；素材哈希见 `fixtures.manifest.json`。

## 9. 图形/解码「慢设备」回退路径（需要先有证据）

- 候选：`ID3D11Fence` + `SetEventOnCompletion` 替代当前的 yield 自旋 + 粗等待回退（第七十七批的
  PERF-01 修复已把 1 ms 定时器量化消掉）。只有在真的出现「fence 等待超过自旋预算」的设备上才有
  收益；当前 RTX 4090 上 fence 本身 268 µs。
- 外部条件：慢设备/集显/WARP 环境下的实测证据。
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
