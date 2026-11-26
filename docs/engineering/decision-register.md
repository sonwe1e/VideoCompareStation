# 决策登记册

更新：2026-11-26。这里记录产品/工程取舍；实现缺口与验收状态见
[问题台账](visual-review-backlog.md)。代码可证明实现，不能单独证明用户已批准某个默认选择。

## 状态与使用

- **已证实**：已记录的选择或实现事实有对应依据；不自动代表真机验收完成。
- **临时假设**：当前采用或建议的方案，尚有列出的决策/证据条件，不冒充用户批准。
- **已否决**：不采用的提案，或已被明确后继取代的旧结论；重新讨论时保留后继关系。
- **未触发**：条件成立前不开展。时间过去、两批没碰到或实现已存在，都不自动改变产品授权。

修改相关行为时才复核对应条目；不要求每个无关小批次重审整册。
记录一句话取舍、依据和具体待定条件，使用符号/文档链接而非易漂移的源码行号。

## 登记内容

| ID | 取舍 | 状态 | 依据与待定条件 |
|---|---|---|---|
| D-001 | 默认严格索引，不对30/60 fps混比自动插值或补帧；另有时间/人工对齐 | 已证实 | [对齐规则](../alignment.md)、`MultiSourceFrameProvider`；默认选择与时间精确性分别解释 |
| D-002 | RGB平均差异为三通道绝对差均值，Alpha独立统计，不混入RGB MAE/MSE | 已证实 | [ADR 0005](../adr/0005-pixel-difference-metrics.md)、`PixelDifference`、`ImagePairLoader::analyzeDifference` |
| D-003 | 视频100%按物理像素（含DPR）；图片真实尺寸与适应窗口明确区分 | 已证实 | [像素尺度契约](viewport-pixel-scale.md)；不可达时禁用并解释 |
| D-004 | 对比图烧录“显示结果/非源文件码值”等标注条的旧方案 | 已否决 | 复制/另存路径已由 D-018 取代；相关输出仍须保存适用的口径说明 |
| D-005 | 图片三图对比 | 已否决 | 2026-09-22 用户明确选择“图片不做3图”；视频三源不受此限制 |
| D-006 | 将放大镜另做独立组件 | 已否决 | 原登记取舍保留，已有缩放/ROI不因旧计划再次造组件；“按住放大”须另核对实际入口，不能据旧报告宣称已实现 |
| D-007 | 当前不扩 AV1/VP9 解码器，维持明确的不支持报错 | 已证实 | MEDIA1样本调查、[媒体支持](../media-support.md)、`MediaProbe`；有真实新素材需求时另评估 |
| D-008 | 三源默认优先固定GT切候选精看，其他布局可切换 | 临时假设 | 默认产品选择仍待真实任务确认；当前已有ThreeUp/ReferenceFocus/AnalysisGrid/DualDifference，旧“没有相关布局”的推断不能作为依据 |
| D-009 | “生成帧只写规则、不建工具”的旧结论 | 已否决 | 与已实现的协议导入/导航不符，由 D-025 更正；不是否决生成帧审查能力 |
| D-010 | 图片格式按README支持矩阵声明，未支持格式如实报错 | 临时假设 | [支持矩阵](../../README.md#支持的格式)已有，具体发布候选仍需格式样本复核；不把扩展名当作可解码证明 |
| D-011 | 日常批次按影响范围验证，硬件/性能证据不要求每次小修改重跑 | 临时假设 | D-021明确开发选择规则；发布仍按既有门禁。2.5.0等历史发布例外仅适用当次，三段式声明不能自动豁免后续发布 |
| D-012 | 批量审查上下文、跨天复盘及进一步旧schema兼容扩展 | 未触发 | 当目录切换成为可感知摩擦或每周反复重开旧目录找缺陷时再评估；已有旧记录兼容不能回退 |
| D-013 | 文件名自然序：数字按量级、大小写折叠，非ASCII按码点；不引入ICU/拼音排序 | 已证实 | `NaturalOrder.h`共享给视频列表与图片游标 |
| D-014 | 默认播放池224 MiB，每源按预算份额与24帧取较小值，不按系统内存总量分档 | 临时假设 | `ReviewRuntime`、`SourceFrameCache`；容量规则已实现，单源长GOP效果待测。4K/10-bit或三源满窗需求触发重评，256 MiB发布红线不变 |
| D-015 | 新增16-bit PNG及Deflate TIFF保存 | 已否决 | [缓存路线](../plans/cache-first-roadmap-2026-10-20.md)明确范围；当前维护PNG/JPEG，JPEG显式合成背景 |
| D-016 | 倒退体验优化以单源为主场景 | 已证实 | 用户2026-10-20素材/操作说明，记录于[缓存路线](../plans/cache-first-roadmap-2026-10-20.md)；不能据此放松既有多源正确性门禁 |
| D-017 | 播放与seek回退共用尾迹保留，未来替代独立反向窗口构建 | 临时假设 | [缓存路线](../plans/cache-first-roadmap-2026-10-20.md)批次B；当前仍保留seed/walk，须先测诊断分账、解码中间帧出口和D3D11VA资源占用，不写成已替换 |
| D-018 | 复制/另存对比图只含纯净画面，观察信息写PNG `Description`；剪贴板不带元数据 | 已证实 | 用户2026-10-21明确选择；`ComparisonExportController`、`ComparisonExportSuppressesSiblingOverlays`；排除标签、徽章、横幅、按钮和letterbox，取代D-004 |
| D-019 | SAM2不进当前发布ZIP，按本机模型/运行库能力显隐入口 | 临时假设 | [2.5.1发布记录](../releases/v2.5.1.md)、`smartSegmentAvailable`；内置或本机安装仍待用户正式选择，内置前需处理S03同步推理与载荷门禁 |
| D-020 | 图片窄档详情用状态栏上方的临时浮层，不改画布尺寸但会暂时遮住底缘 | 临时假设 | `ImageWorkspace.imageCompactDetailsPanel`、[窄窗约定](../plans/ux13-narrow-window-redesign.md)；是否接受临时遮挡待用户复核，不能自行改写“不遮画布”目标 |
| D-021 | 日常修改按行为、调用者和风险选验收范围，小而隔离的修改不默认追加全仓测试/lint | 已证实 | 用户2026-10-22明确授权；[构建选择表](../building.md#开发循环与完整验收)、AGENTS；公共契约/广泛跨层/全局工具链/影响不明/发布仍保留完整门禁，耗时收益未测 |
| D-022 | 图片标签按审查任务组织、重复素材聚焦、最多12个、不跨重启、总工作集1.5 GiB；目前共用一个按路径归属的编辑会话 | 临时假设 | 用户按行业惯例授权，`ImageTaskHostTests`与主窗ImageTab契约；独立编辑会话和窄窗/DPI真实体验仍待验/后续设计 |
| D-023 | 比较对常驻互斥按钮；显式选对从全组视图回到上次两路模式，C键仅固定GT切候选 | 已证实 | 用户2026-10-23提案、`CompareModeBar`、`submitDifferenceEdge`、主窗PairEdge/PairSelection契约及SideBySide渲染回读；真机连续切对待验 |
| D-024 | 视频标签按任务存状态，后台不解码；切回重开/差量恢复且保持暂停；身份为素材组多重集＋参考源，AB与AC不合并 | 临时假设 | [完整契约与决议](../plans/video-task-tabs-design.md)、`VideoTaskHostTests`、主窗VideoTabs契约；上限12，不保存跨重启/对齐分析/手动锚点，文件夹导航全局唯一；恢复时延、稳定性与真实使用反馈待验 |
| D-025 | 生成帧来源由用户导入的显式协议确定，不自动按奇偶或命名猜测 | 已证实 | `InterpolationProtocolRepository`、`InterpolationProtocolController`、`TransportBar`协议导航和`SampleExportController`入口已存在；更正D-009，自动识别扩展仍需单独需求 |
| D-026 | 返回查看保留编辑会话；编辑结果直接比较采用按版本固定的临时 RGBA8 快照，A 原图、B 含标注结果 | 临时假设 | 用户2026-10-27批准体验改进；[实施方案](../plans/ux-continuity-2026-10-27.md)。同版复用、新版独立，计入图片任务预算；快照不替换源、不伪装为磁盘路径，不直接持久化问题记录。实现与行为测试可验证，真实连续操作体验仍待走查 |
| D-027 | 暂停时走带常驻；1.2 s 自动淡出只属于播放，恢复播放且指针不在控件上时重新起表 | 已证实 | 用户2026-11-26明确选择"暂停时走带常驻"；`PlayerOsc`、`ui.player_osc` 的 `test_paused_frames_keep_the_transport_visible`（暂停 1.6 s 仍可见、恢复后按倒计时隐藏）；真机连续暂停/播放观感仍待走查 |
| D-028 | 指标泳道保留两个开关（收起态表头 + 状态行按钮），不做"每状态只露一个" | 已证实 | 用户2026-11-26选择保留双入口；收起态表头开关是键盘可达的唯一入口（`MetricTimelineLane.qml` 注释），`ui.player_osc` 的 `test_metric_lane_toggle_answers_hover_and_keyboard_focus` 与 `test_metrics_summary_row_toggle_expands_the_lane` 分别钉住两条路径；审计把它记为缺陷属误判 |
| D-029 | UI 契约用例默认允许并行（`DVS_UI_TESTS_PARALLEL=ON`，即不再给这些 gtest 用例挂 `RUN_SERIAL`） | 临时假设 | 2026-11-26 实测 172 用例：串行 420.8 s、并行 226.2 s（快 46%），两轮均 172/172、无超时；10 与 40 用例小批同形。CI 不受影响（`CTEST_PARALLEL_LEVEL=1` 仍逐个跑）。**待定条件**：只有单机证据，未在负载更高的机器或 CI 并行配置下验证；任一并行运行超时或抖动即回退 OFF 并记录 |
| D-030 | 时间线缩略图弹层"压住状态行"问题按可接受风险结案，不为此改布局 | 已证实（真窗口几何） | 2026-11-26 用真实应用证据运行（`CompareStation.exe --ui-video-evidence`，1440×900）测得：弹层 `x=8 y=-120 w=192 h=114`，**底边在自身容器 y=-6**（整体在容器原点之上，留 6 px 间隙）；状态行 `x=16 y=28 w=1380 h=16` 且在默认暂停态**不可见**（`visible=0`）。弹层整体位于容器上边界之外，无法覆盖容器内部下方的内容，"压住状态行"在 1440×900 下**不可复现**。**待定条件**：仅测了 1440×900 默认态，其它 DPI/紧凑布局未测；一旦截图显示遮挡立即重开 |
| D-031 | 全局编译定义 `NOMINMAX` 由 CMake 统一提供，源文件内不得再裸 `#define`；全局编译标志改动后必须跑一次 `release` 预设构建 | 已证实（release 预设构建） | 2026-11-26 `release` 预设首次构建失败：`src/app/StartupFailureReporter.cpp(4): error C2220` + `warning C4005: 'NOMINMAX': macro redefinition`；`dev` 树因该 TU 未用新命令行重编而未暴露。移除裸定义后 `release` 构建+`ui.player_osc`/`ui.ImageWorkspaceManual` 通过（261.6 s，退出码 0），`dev` 复测同样通过。**待定条件**：其它预设（`dev2`、CI 并行）未逐一复测 |
| D-032 | 绑定循环预算归零：尺寸/位置决策不得读取已布局几何（`x`/`width`/`implicitHeight`）作为输入链的一环 | 已证实（见证窗口 geometry 文件） | 2026-11-26 `binding_loops=0 budget=0`（此前 3 条：`ComparisonViewport` 牌匾宽度←标签 `implicitWidth`、`ImageWorkspace` 两处文本 `height`←`implicitHeight`、`TransportBar` 紧凑行 `x`←`buttons.x`→`wrapsColumns`→层高→窗口高→`compactChrome`→`x`）。三处修法：不受约束的隐藏测量 `Text`、固定行高 token、用隐式宽度做算术而不再读 `x`。全链路 7/7 通过（含 release 构建与 ZIP 校验）。**规则**：`compactChrome` 由窗口高度派生，任何"由自身布局结果决定的尺寸"都会与它闭合成环。 |
| D-033 | 绑定循环零预算的证据范围：`binding_loops=0` 只对见证用例实际 resize 过的 **1440×900 与 960×640** 成立 | 已证实（用例自身尺寸） | 2026-11-26 核对 `MainQmlContractTests.cpp`：计数器在该用例内安装，用例内 resize 到 1440×900（宽屏）与 960×640（紧凑）各两次，故零循环覆盖两个层级。**未覆盖**：1280×800 等中间宽度、高 DPI——`QT_SCALE_FACTOR=1.5` 下该用例通过（16.7 s）但未写证据文件，故该缩放无循环计数。**待定条件**：任一中间宽度或 DPI 出现循环即重开。 |
| D-034 | UI 契约用例**回退为串行**（`DVS_UI_TESTS_PARALLEL=OFF`），撤销 D-029 的"默认并行"临时假设 | 已证实（抖动复现） | 2026-11-26 在 `-TestJobs 2` 下 `ui.MainQmlContractTests.StartupVideoOpenCommitsWorkspaceOnlyAfterSuccess` 失败于 `imageWorkspace->hasActiveFocus()`（期望 true，实际 false，9.0 s）；单独运行该用例**通过**。这是 D-029 预设的触发条件（"任一并行运行超时或抖动即回退 OFF 并记录"），故回退。代价：UI 契约套件约 226 s → 421 s（历史测量）。**待定条件**：若定位到焦点竞争的具体成因并修复，可重新评估并行。 |
| D-034 | UI 契约用例**回退为串行**（`DVS_UI_TESTS_PARALLEL=OFF`），撤销 D-029 的"默认并行"临时假设 | 已证实（抖动复现 + 串行实测 246.8 s） | 2026-11-26 在 `-TestJobs 2` 下 `ui.MainQmlContractTests.StartupVideoOpenCommitsWorkspaceOnlyAfterSuccess` 失败于 `imageWorkspace->hasActiveFocus()`（期望 true、实际 false），单独运行**通过**——正是 D-029 预设的触发条件。回退后整套 **172/172 通过、246.8 s**（并非原先估计的 421 s，串行代价比预想小得多）。**待定条件**：若定位到焦点竞争成因并修复，可重新评估并行。 |
| D-035 | UI 契约套件**维持串行**；并行的实测收益只有约 5.6%（232–234 s vs 246.8 s），不足以抵消抖动风险 | 已证实（3 次并行运行） | 2026-11-26 焦点等待修复后连跑 3 次 `-TestJobs 2`：**172/172 × 3**，耗时 233.6 / 233.1 / 232.4 s；串行为 246.8 s。D-029 早期"并行快 46%"的对比来自另一次串行测量（420.8 s），在当前机器上不成立——本机串行主要由窗口创建主导。结论：**保持 OFF**（D-034 生效），把并行当作逐次实验而非默认。**待定条件**：若将来套件结构变化使并行收益明显（例如窗口复用），重新测量后再议。 |
| D-036 | **不得给已自带 `objectName` 的组件实例再设 `objectName`**：实例化处的赋值会覆盖组件内部默认值，静默破坏所有按原名字 `findChild` 的代码 | 已证实（2026-11-26：`TabbedInspector` 内部为 `objectName: "tabbedInspector"`，外部加 `objectName: "alignmentBar"` 后 4 个契约用例 `findChild` 全部拿到 `nullptr`；撤回该行后 4/4 恢复） |
## D-038 实例级赋值会覆盖组件自身的绑定

`objectName`、`width`、`height`、`text` 之类的属性，一旦在**实例化处**写死，组件文件里对同名属性的**绑定就不再求值**。
它们不会报错，属性看上去"也设了值"，只是值与组件想表达的不同。

已两次踩到：`objectName`（第 112 轮，覆盖后四个契约用例失败）和 `width`（第 125 轮，宽度钳制整段失效）。
QML 内部子对象的名字不受影响——被覆盖的只是**组件根对象**上的那个属性值。

因此：组件自己承担语义的属性（命名、内容、尺寸计算）不要从实例上再写一次；
需要外部决定的，用显式 `property` 暴露，让组件内部保留绑定。

`tools/quality/check-objectname-shadowing.ps1` 固化了其中**最危险的一类**（`objectName`）：
扫出"实例给一个自己命名的组件又设了 `objectName`"的站点。当前 9 处历史站点带理由列入 allowlist，
**新增站点直接失败**，必须显式加理由才能通过。`width`/`height`/`visible` 不进这个检查——
从实例传尺寸是常态，纳入只会让门禁变成噪声。
## D-039 错误提示优先于"绝不遮挡"

A3 的结论是"提示不会盖住停靠面板"，靠的是 `noticeWidth = stageRight − stageLeft − 48`。
但那条公式在舞台极窄时会算到 **0**：提示仍然 `visible: true`，宽度却是 0——**等于没有提示**，而用户恰好就是在这个时刻需要知道为什么打不开。

因此给 `OpenFailureNotice` 加可读下限 `minimumWidth = 200`：宽度取 `min(自然宽度, max(允许宽度, 下限))`。
代价是**极端窄舞台下允许与面板重叠**。这是有意取舍：**能读的错误提示胜过不遮挡的空白**。
A3 的"构造上不遮挡"在正常舞台宽度下仍然成立（`noticeWidth` 远大于 200），只有算到 0 的病态情形才让步。
