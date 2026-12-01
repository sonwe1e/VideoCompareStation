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
| D-013 | 文件名自然序：数字按量级、大小写折叠，非ASCII按码点；不引入ICU/拼音排序 | 已证实 | `NaturalOrder.h`共享给视频列表、图片游标与图片配对模型（配对模型原先漏用，第七十二批补上） |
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
## D-040 像素读数相同不等于布局已稳定

UI 用例里用"等两次读数一致"来判断"布局稳定了"，看着稳妥，实际**不成立**：布局在重排途中会出现**平台期**，
两次相同读数可以在中途出现，判据随即放行，后面的重排还没发生。

实测代价：把 `tst_video_file_sidebar.qml` 里的 `wait(30)` 换成"两次 `height` 相同"后，
该用例 **连跑 4 次全失败**，读数从健康的 **60 px** 掉到 **26 px**；
撤销该改动后立刻回到 **0 失败**。同一份产品代码，读数会因为我怎么等而不同。

规则：
- 判断"布局稳定"要**跨一轮渲染**（例如 `waitForRendering` 之后再采样），或用**布局状态**做判据，不要用像素值重复。
- 用例里固定 `wait(N)` 之后直接断言几何，等于假设重排在 N 毫秒内完成；机器一慢就误报。
- 反过来，**看到几何断言失败先怀疑等待方式**，再怀疑产品布局——本轮就是拿产品布局当嫌疑犯，白跑一轮。

`tst_player_osc.qml` 的 `waitForStableGeometry` 用的是同一类判据（两次映射原点一致），
目前 11 次连过，但**同样有平台期风险**；它若将来偶发失败，先查这个判据，不要先改产品。

## D-041 验证预算按"抓到过什么"分配

一段密集开发（2026-11-26 至 11-27）的实测账，用来决定以后该重复什么、不该重复什么：

| 环节 | 次数 | 抓到问题 | 结论 |
|---|---|---|---|
| 全量套件 | **26** | **5 次红**（`fullsuite` / `full5` / `full8` / `full9` / `full22`） | 命中率约 19%，**值得跑，但按切片跑** |
| 定向套件/门禁 | **587** | 其中 **83** 份日志含失败 | 大部分是有意的负向控制（见下） |
| 负向控制（故意破坏后重跑） | **43** 份日志，**27** 出现预期失败 | 抓出 **2 条假用例**：标题用例的期望值可被旧字面量满足、紧凑错误提示"只断言对象存在" | **每条新用例必须配一条**，否则只是自称覆盖 |
| 只确认通过的定向运行 | **504** | 0 | 单次确认有价值；**同样的输入重复确认没有**，只有存在"间歇"假设时才重复 |

由此定下三条：
1. **一条新用例落盘前必须有一次能失败的证明**（负向控制或对已知坏输入的期望失败）。做不到就如实标注"仅结构修复"，不要写成效用。
2. **重复运行只在有间歇假设时才做**，并给出统计门槛（例如"故障率约 1/3 时，11 次连过残余概率约 1.2%"）。没有假设的重复是纯消耗。
3. **全量按切片跑**：一次产品改动跑一次全量；纯文档或脚本改动跑对应门禁即可。本轮把 26 次全量压到"每次切片一次"本可以省下约三分之一时间。

另有一条工具纪律：**后台任务只用工具自带机制**，不要在命令里再套一层 `Start-Job`——那会造出不受控、日志不可信的孤儿进程（本轮实际发生过一次，已终止重跑）。

## D-042 系统高对比度：先补"看得见焦点"，不接管配色（临时判断，待确认）

查证 `DS-03` 的前提：`src` 全树对 `SystemPalette` / `highContrast` / `SPI_GETHIGHCONTRAST` 的命中数为 **0**。**应用完全不读 Windows 高对比度设置**，这条成立。

影响面量化：读 `Theme.focus` 的站点 **42 处**（`ImageWorkspace.qml` 10、`CompareModeBar.qml` 4，其余多为 1–2）。焦点环的颜色与宽度都由这些站点从 `Theme.focus` 静态取，而 `VcsTheme.js` 是 `.pragma library`（值在加载时复制），**因此"改 Theme 一处就自适应"做不到**——要么改 42 个站点，要么引入运行时可绑定的颜色来源。

两个选项：
- **A 尊重系统配色**：读到 HC 时整套配色改用系统 palette。改动大、要重新校准对比度与全部视觉基线，属于产品级改版。
- **B 只补最小可见性**：保持自有配色，仅在 HC 生效时把**焦点环**换成高对比度安全的颜色/双描边。键盘用户在任何背景下都看得见焦点，且**不覆盖用户的任何配色选择**。

**本条按 B 记为临时判断**，理由：A 会改变整个视觉基线（等于重做设计），需要主人确认；B 是**纯增量**、可逆、不宣称"已适配高对比度"。**若主人要求 A，本条作废，不要把它当成已定方向。**

实施成本（B）：平台层一次 `SPI_GETHIGHCONTRAST` 查询 → 暴露为 QML 可绑定对象 → 焦点环取色改为绑定该对象 → 42 个站点里**只有使用 `Theme.focus` 作焦点色**的那些需要改；纯静态主题下不做全量替换。分两步走：先加检测与可绑定属性（可测），再逐站点接管（可分批）。


## D-043 · 每帧发布态的分配是设计必需，不做复用

**问题**：PERF-01 把上传暂存改为跨帧复用后，`GpuFrameSet`（slot 向量）与 `GpuFrameResource` 仍每帧分配。是否也要复用？

**结论：不复用。这是不可变发布契约的固有代价，不是缺陷。**

证据：
- `GpuFrameSet` 是 `final`，只能经 `create(context, frameId, std::vector<GpuFrameSlot>)` 构造，全部访问器为 `const`（`const&` / `std::span<const>` / 指向 const 的指针），并**按值持有** `slots_`。
- `FrameMailbox` 持有 `std::shared_ptr<const GpuFrameSet>`：发布新帧时旧帧**仍可能被持有**；`D3d11ComparisonRenderer` 另持有 `pixelProbeBatchSet_`。复用同一块 slot 存储 = 与渲染线程的数据竞争。
- 单帧成本为一次 `make_shared` + 一次向量 move（60 fps ≈ 120 次分配/秒），相对纹理上传可忽略。

**防回归**：`a95f59f` 新增 `GpuTransferActorTests.PublishedSetKeepsItsOwnSlotsWhenTheNextFrameIsPublished`——发布 A → 持有 A → 发布 B → 断言 A 的 `frameId`、slot 数量、每 slot 的 source 与 `GpuFrameResource` 身份不变，且 `A.get() != B.get()`、`slots().data()` 不同。
**负向控制（独立做过两次，两种破坏方式）**：实现者的做法（复用静态 slot 向量 + span）与我的做法（每帧重发首个 set，使 A/B 为同一对象）**都**让该用例失败；生产代码已 `git checkout` 还原，`git diff --stat -- src` 为空。

**若将来要再评估**：只有在真机上用分配探针/ETW 证明该分配在 60 fps 场景中可见时才值得重开；当前**没有任何测量**支持它。

## D-044 · 等价按键的同一种手势必须表现一致（走带加速的归位方向）

**现状（`dd8960e`）**：按住 `←/→` 走新的重复加速（300 ms 后每 60 ms 步进 5 帧）；按住 `A/D`、逗号句点、以及走带按钮仍走 E04 的 jog（250 ms 阈值 + 媒体时钟匀速走 + HUD + Esc 取消）。

**问题**：`←` 与 `A` 在产品里是**同一件事**（上/下一帧）。现在**按住**它们得到两种不同行为，且箭头路径**不再点亮 jog HUD、Esc 也不再能取消**。用户能直接感受到这种不一致，这比我原本想加的手感更值得优先。

**判定**：加速本身是对的（专业播放器都有），但**归属错了**——它应该在 `JogStateMachine` 里，让 A/D、箭头、按钮、OSC 长按共享同一套加速曲线与 HUD/Esc 语义。

**已落地（2026-11-27，`34b45df`）**：加速搬进 `JogStateMachine`——走带开始 300 ms 后步长由 1 帧变 5 帧并保持到松手；单次点按仍是 1 帧。提交给协调器的命令仍是 ±1：加速只改变"每个帧间隔要求走多远"，因此交互式走带流不变，不会退化成 5 帧的精确 seek。`HoldKeyHandler` 的重复模式与 `JogKeyHandler.arrowKeysEnabled` 一并删除（没有其他使用者），箭头回到 jog，HUD 与 Esc 取消与 A/D 完全一致。

守卫用例：`JogKeyHandlerTests.ArrowAndLetterKeysDriveTheSameJogTransitions`（`←` 与 `A` 同一相位序列、同一命令序列，都置为 HUD/Esc 所看的活动态）、`JogStateMachineTests.WalkStepsOneFrameThenFiveFramesAfterTheAccelerationThreshold`（点按 1 帧；30 fps 下加速前后同样 100 ms 分别走 3 帧与 15 帧；松手后两拍不再前进）、`MainQmlContractTests.HeldArrowKeyDrivesTheJogHudAndEscapeExactlyLikeTheLetterKey`（真实 QML：`jogActive`、HUD 文本、`jogging`、Esc 取消、失活停止，箭头与 A 的观测逐项相等）。

**负向控制**：把加速系数改回 1（恒 1 帧）、重新构建、只跑新加速用例 → 失败原文：
`error: Expected equality of these values: host.submittedSteps.size() - stepsAtThreshold Which is: 3 / 15U Which is: 15 / after 300 ms of walking each frame interval must carry five frames`；把源码按备份逐字节还原并为 `JogStateMachine.cpp` 重新构建后，jog/hold 32/32、`MainQmlContractTests` 178/178 全绿。
**未验证**：真机键盘自动重复（用例发送的是合成 `QKeyEvent`，不是 OS 重复）；真机计时精度与手感未走查。

**规则**：**等价按键（`←` 与 `A`）的同一种手势必须走同一条实现**。新增手势前先问"这是不是已经在别处有实现"。

## D-045 · 走带加速从"开始走"起算，总计 550 ms，这是基准之内的选择

**问题**：按下方向键到加速生效要多久？实现里是 **250 ms（按住阈值）+ 300 ms（加速阈值）= 约 550 ms**。

**结论：保持现状。这不是缺陷，我的 backlog 条目（UX-JOG-02）把它写得像缺陷，是错的。**

依据：
- 代码里两条常量各自有语义：`kHoldThreshold{250}`（区分轻点与按住）、`kAccelerationThreshold{300}`（走带已持续多久开始加速）。`jogStart_` 在**进入 Jogging 时**赋值（`JogStateMachine.cpp:88`），所以加速时钟从**开始走带**起算——这是有意的，否则 300 ms 会紧贴 250 ms，等于"一开始走就加速"。
- **已有用例把整条链路钉死**：`WalkStepsOneFrameThenFiveFramesAfterTheAccelerationThreshold` 里直接写 `walkStart = kHoldThreshold`、`accelerationStart = walkStart + kAccelerationThreshold`，并断言轻点 1 帧、走带 1 帧/间隔、越阈值后 5 帧/间隔。
- **参照点**：键盘长按重复的系统默认延迟约 **500 ms**（Windows），550 ms 落在同一量级。

**规则（补一条）**：**没有参照点就不叫"太慢"**。一个时间数字本身不是缺陷，必须与基准（系统默认、既有交互惯例、或测量出的用户期望）对比后才能判定。我这次就是没找参照点就把它写进了 backlog。


## D-046 · 保存类动作不得把审查素材当作写入目标

**问题**：另存/导出/记录的对话框允许用户把目的地选成正在审查的素材文件。选错一次，原片就会被
副本、截图、片段或 JSON 覆盖。

**结论：任何用户指定的写入目标只要与审查素材同名（或缺省扩展名就落在媒体类型上），一律拒绝并
说明原因；不接受"系统还会再问一次覆盖"作为保护。**四处实现与证据：

- 编辑副本：`ImageEditController::saveCopy` 拒绝会话自身的源，以及 `setProtectedSourcePaths` 声明的
  对侧（`ImageWorkspace.beginImageEdit` 在会话开始后立刻声明另一显示槽的对侧）；变异证据：让
  setter 不存任何路径，`saveCopy` 返回 true 且对侧文件被创建。
- 对比图另存：`Main.qml` 的 `comparisonSaveTargetIsReviewedSource` 用共享的 `sameLocalPath` 与
  `controller.sourceUrls` 比对，对话框在事务写入前拒绝。
- 片段导出：`ClipExportController::exportRange` 拒绝目标匹配已验证比较的**任一**源（导出器是流拷贝
  并会截断目标）；变异证据：关掉比较后导出真的在源文件上启动（`busy()` 变 true）。
- 问题记录另存：`IssueLogController::saveIssues` 拒绝媒体扩展名（日志是 JSON）；它不依赖会话状态，
  因此连"与对话框同目录的素材文件"也保护到。

**规则**：**写操作的保护点是"控制器里的事务写入之前"，不是对话框的默认文件名**。新增任何
用户可选目标的写入动作时，先问"它会不会落在审查素材上"，并补一条能失败的用例（分离运行：让守卫
失效后用例必须红）。
