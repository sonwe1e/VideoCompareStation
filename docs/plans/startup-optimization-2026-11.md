# 启动优化设计方案（2026-11 轮）

- 作者：architect（task-3）；日期：2026-11-03
- 输入：T1 基线与剖析（`out/verification/startup-b0/analysis.md`，下称【T1】）、历史实验记录
  （[docs/engineering/startup-performance-v2.md](../engineering/startup-performance-v2.md)，下称【v2 文档】）、
  T2 外部调研（Avidemux 同机对照已回填 §10；QRhi/D3D11 节由 architect 自行检索完成，
  记录 `out/verification/startup-b0/qrhi-d3d11-research.md`；其余节见 researcher 的
  `out/verification/avidemux-baseline/research.md`）
- 基线：HEAD `bb9ae4f` 增量 release（sha256 `cb859fa3…9a60`，
  `out/verification/startup-ab/baseline/CompareStation.exe`），热缓存、5 轮 + 1 预热
- 裁判纪律：**同日 A/B 为唯一裁判**；跨日数字只作背景。本轮所有需要首帧层的测量统一
  `-PostWindowGraceMs 2500`（lead 2026-11-03 确认的协议修正：默认 300 ms 会在启动请求
  提交前关窗，采不到 kind 0/4/8）
- 本文件只做设计，不含产品代码改动；实施由 executor（task-4）按 lead 确认后的顺序执行

## 1. 现状分段账（无文件，中位，ms；来源【T1】§1.2）

| 归属 | ms | 占 spawn→exec（791.0） | 可压缩性判断 |
|---|---|---|---|
| 进程装载（spawn→runDesktop-enter；含 FFmpeg ~1.9、Qt 导入集） | 13.9 | 1.8% | 方向④上限 1.9 ms |
| QGuiApplication 构造 + qwindows 平台插件 | 23.3 | 2.9% | 无（记录备查） |
| 装配杂项（broker/runtime/context/surface-bound/show 尾/尾部） | ~10 | 1.3% | 已无归因价值 |
| **QML 装载 + 整树实例化**（context-ready→qml-loaded；内含 splash 绘制 30.5、Controls 风格链 ~6.6） | **398.4** | **50.4%** | 方向②/新候选（①预编译已关闭，(b) 类型构建主导，见 §3 分解） |
| show 前 chrome（`winId()` 24.1 + DWM/杂项 2.5） | 26.6 | 3.4% | Step 8 已否"后移"方案 |
| **show() 阻塞**（sg-init 226.1 + SG 后首帧 88.1 + show 尾 8.0） | **319.7** | **40.4%** | 方向③：~175 ms 可并行（C4-a，待 spike） |

带文件场景结构一致（QML 段 401.1、show() 全段 321.9，中位）；首帧链（grace 运行）：
spawn→kind 8 = 866.1，"可见但空白"窗口 ~390 ms（由 splash 覆盖，splash ~74 ms 上屏、
首帧交换时撤除）。**用户可见内容的到达时刻 ≈ window-first-frame ≈ 786 ms（spawn 对齐）**，
外部 477 ms 是 opacity-0 透明窗口的句柄出现时刻（【T1】§2.2），解读时不得混用。

## 2. 候选总表与推荐顺序

| # | 候选 | 方向 | 预期收益（中位，ms） | 依据强度 | 契约影响 | 风险 |
|---|---|---|---|---|---|---|
| C0 | 编译/实例化拆分探针：预热引擎双次 create 计时 + 偏度对照（无产品行为改动） | ①的前置门 | 0（测量实验） | 事实（历史方法 + 对照设计） | 零 | 低 |
| C1 | Controls 风格链 worker 预热 | 新候选 | **+3.8~+7.6 ms（实测回归；已回退 7f7cb58）** | 四对交替 A/B + 机制 trace 证实 | 零 | 低（已化解） |
| C2 | qt_add_qml_module + qmlcachegen 预编译（已落地并回退） | ① | **~10 ms（实测，噪声级）；方向已关闭** | A/B 实测 + (a)/(b) 分解 | — | **已回退**（9fded8d revert） |
| C3 | NearbyFramesCard + FileAssociationDialog 懒加载 | ② | **未测（受阻关闭，未落地）** | 尝试记录（三层约束） | 零测试改动（门控方案） | **受阻关闭**（交互回归未修） |
| C4-a | show() 段设备初始化并行：worker 预创建 D3D11 + setGraphicsDevice 采用 | ③ | **−174 ms（同日 A/B 实测，verdict 通过；98299b0）** | 四对交替 A/B + 功能复验 | 高（设备生命周期，已处置） | 高（已化解） |
| C4-b | 适配器钉定（fromAdapter/fromRhiAdapter） | ③附带 | 个位数 ms（估计） | 实测证伪"枚举主导" | 随 C4-a | 低 |
| C5 | FFmpeg DLL 延迟加载 | ④ | ≤1.9（热缓存） | 实测 | 高（20+ 文件导入点） | 中 |

**执行顺序与终态（2026-11-03，lead 确认）：C2 落地→A/B 噪声内→回退（revert 8031569，
方向①关闭）→ C4-a spike（GO）→ C4-a 整改落地（98299b0，正式 A/B verdict 通过，−174 ms
中位）→ 剩余：C1 → C3；C5 不做。**
方向①（预编译）已关闭：bytecode-only 判别实验证明字节码已被消费，但首次装载的 ~280 ms
是每引擎首次类型/属性缓存构建 (b)，与源码/字节码无关；cachegen 只消除 (a)≈0。
详见 §3 的 (a)/(b) 分解——QML 段唯一被反复证实的压缩手段是懒加载（C3）。
C4-a 已兑现为当前最大单项收益（同日 A/B sg-init −174 ms 中位、可交互时点 −164～−203 ms、
首帧 −171～−203 ms，D3D11VA 全保持，185/185 测试过，exe +3 KB）。
C1 已实测回退（目标段一致 +3.8~+7.6 ms 回归；副产：该段噪声底校准 ±0.5~2.1 ms）。
C3 尝试后受阻关闭（两个交互回归未修、收益未测；三层约束记录见 §4，未来重访入口）。
**四个方向 + 两个新候选的终态：只有 C4-a 兑现（−174 ms 中位）；C2/C1 已回退；
C3 受阻关闭；C4-b/C5 不做。** QML 段（(b) 主导）与窗口出现口径（落后 Avidemux
~150 ms）的进一步压缩留待未来轮次（入口：懒加载的时序约束解法 / 冷启动协议）。
每项落地 = 一个 Conventional Commit + 同日 A/B + 受影响测试，任一证伪条件触发即回退并保留
反例数据（照 Step 2/8 做法）。

## 3. 方向①：qt_add_qml_module + qmlcachegen 预编译（C2）——**方向已关闭**（2026-11-03 回退；全文保留作反例与 (a)/(b) 机制记录）

### 机制

把 QML 从 `qt6_add_resources(dvs_ui_qml_resource_sources dvs_ui_qml_resources.qrc)`
（`src/ui_qml/CMakeLists.txt` L147，运行时编译）迁移到 `qt_add_qml_module`
（`TARGET_PATH "qml"` + 每文件 `QT_RESOURCE_ALIAS`，保住全部 `qrc:/qml/<file>` URL），
开启 qmlcachegen 字节码预编译，缓存单元经**显式 `Q_INIT_RESOURCE`** 链入 exe。
备选 qmltc（AOT 编译为 C++）编译期成本更高，不作为首选。

已核实的事实【T1】§3.3/§4：51 个 QML 文件 1495 KB（ImageWorkspace 444 KB、Main.qml 311 KB）；
`qrc:/qml/` URL 在产品代码 1 处（DesktopApplication.cpp L464）、测试 33 处
（MainQmlContractTests 31 处【其中 2 处为内联 `import "qrc:/qml/VcsTheme.js"`】+
ViewportPixelScaleTests 2 处）被引用；
vcpkg Qt 6.11 工具链含 qmlcachegen.exe 与 qmltc.exe。

### 预期收益及依据（2026-11-03 归因定稿：H2，缓存送到但省不掉）

**C2 已落地（commit `9fded8d`）并完成同日 A/B（verifier，`out/verification/startup-ab/runs/c2-ab-{nofile,onefile}.md`），实测收益处于噪声内：**

| 指标（候选 − 基线，中位） | nofile | onefile |
|---|---|---|
| context-ready → qml-loaded（合并段） | **−7.7**（415.7→408.0） | **−9.7**（415.1→405.4） |
| spawn → exec | −12.6 | −10.1 |
| spawn → 首帧提交（kind 8） | — | −9.8 |
| spawn → 窗口 | −4.5 | −6.5 |
| exe 体积 | +6.15 MB（3,268,608 → 9,420,800） | 同 |

**归因（H2：字节码被消费，但首次装载的大头不是字节码可省的部分；
executor bounded 判别实验 `out/verification/c2-cache-hit/`）：**

- **判别实验（bytecode-only）**：探针 exe **未链接 raw_qml_0 源码**（exe 内无该符号，
  即无任何源码资源），直载 Main.qml **成功** → QmlUnitCache 钩子**确实供出字节码**
  （architect 子诊断①"钩子只对模块 import 生效"被证伪——直载也供）。
- **但缓存送达不产生收益**：bytecode-only（construct 35.3 / create#1 313.5）≈
  源码基线（36.6 / 284.8）≈ with-source（32.3 / 308.6），而预编译地板 2.5 / 64.1。
  即首次 create 的 ~280 ms 与"源码还是字节码"无关。
- **机制结论（C0 探针估计作废的原因）**：首次 create 的 ~280 ms 是
  **(b) 每引擎首次类型编译 / 属性缓存构建**（51 文件、~167 元素的 QQmlType 与
  property cache 首次构建），cachegen 只消除 **(a) 解析 + 字节码生成**，
  而 (a) 在本树可测 ≈ 0（bytecode-only 与源码基线同速）。C0 探针的"预编译 46 文件"
  对照把 (a) 和 (b) 一起消掉，故其「编译子项 ≈261 ms」绝大部分是 (b)，
  **不是 qmlcachegen 可省的部分**——该估计作废。
- **历史结论闭环**：Step 2 的原始归因（"解析+字节码 ≤20 ms，该段由整树实例化主导"）
  与 Step 8 的"实例化主导"均被证实；本轮 C0 的 261 ms 是同一成本的更细粒度刻画
  （首次类型/属性缓存构建），而非新的可省项。
- **方向关闭**：qmlcachegen / qmltc 预编译对本应用**省 ~0**（任何装载路径下 (b) 都
  要付）；C2'（模块 import 化 / 资源只含缓存）失去机制基础——缓存早已送到，问题不在
  送达。**预编译方向整体出局**（Step 2 之后的第三次确认）。
- **处置（lead 2026-11-03 已决断）**：**回退 C2 落地提交**（executor 执行
  `git revert 9fded8d`；+6.15 MB 死重、收益 ~0），保留提交与
  `out/verification/c2-cache-hit/`、`out/verification/startup-ab/runs/c2-ab-*.md`
  作反例。
- **对方向②的含义（重要）**：(b) 是 QML 段的主导成本且只能靠**少实例化/少装载**削减——
  Loader 懒加载把组件的 (b) 推迟到首次打开（Step 3/4 已实测 −56 ms）。剩余急切重组件
  的逐个外推值（C3 两项 ≤7.2 ms）不变，但机制地位升格：这是 QML 段唯一被反复证实的
  压缩手段。

### C2'（模块 import 化 / 资源只含缓存）：**关闭**（2026-11-03）

曾设想用"模块 import 装载"或"资源只含缓存"让 QmlUnitCache 钩子供出字节码。
bytecode-only 判别实验证明**钩子在直载路径本就供出字节码**（无源码也装载成功），
问题从来不是送达；首Create 的 ~280 ms 是 (b) 每引擎首次类型/属性缓存构建，
**任何字节码缓存路线都省不掉**。C2' 失去机制基础，关闭。qmldir/插件链重做、
33 处引用改造成本与一个已被证伪的机制，不值得投入。

### (a)/(b) 分解（本轮机制产出，后续所有 QML 段工作的出发点）

context-ready→qml-loaded 的 ~398 ms 分解（中位，依据 C0 探针 + bytecode-only 判别）：

| 成分 | 量级（ms） | 含义 | 可压缩手段 |
|---|---|---|---|
| splash 绘制（并行线程） | ~30 | 启动画面上屏，不阻塞 GUI | 无（已并行） |
| **(b) 每引擎首次类型编译 / 属性缓存构建** | **~260** | 51 文件、~167 元素的 QQmlType/property cache 首次构建（首 create 主体） | **只有懒加载**（Loader 把组件的 (b) 推迟到首次打开；Step 3/4 实测 −56 ms） |
| (a) 解析 + 字节码生成 | ≈0 可测 | cachegen/qmltc 唯一能消除的部分 | 预编译无效（已证） |
| 其余（Main 自身编译残留 + 绑定装配 + 实例化） | ~100 | 含 C1 的风格链 ~6.6 | C1（≤6.6）、按 0.11 ms/对象外推的懒加载 |

**结论：QML 段是"类型构建 + 实例化"主导，"编译期缓存"路线（qt_add_qml_module /
qmlcachegen / qmltc）整体出局；唯一被反复证实的压缩手段是少实例化/少装载（懒加载）。**

### 成本/风险

- 构建系统迁移面：51 个别名声明、模块目标与静态库组织、qmllint/qmlls 的导入路径、
  `quality.qmltypes_contract` 与 `quality.release-contract` 门禁、CPack 载荷门禁
  （exe +2.9～8 MB 需按打包规则说明）。
- **Step 2 的 payload 丢弃教训**：静态库（NO_PLUGIN）场景下链接器会丢弃 cachegen 单元，
  exe 只 +2 KB 且引擎静默回退源码——必须在模块库之外的翻译单元显式
  `Q_INIT_RESOURCE(<模块名>)`，并在验证中核对 exe 体积增量（不是只看构建成功）。
- 迁移期 URL 漂移风险：任何一处 URL 未保持 = 装载即失败的测试红。

### 契约影响

URL 全保持则**测试零改动**（33 处 `qrc:/qml/` 引用继续有效）。风险点是 qmldir/
模块导入语义变化对 `qmllint --max-warnings 0` 与 Dvs.Ui .qmltypes 生成链路的影响，
实施时需同步核对 `cmake/NormalizeQmlTypes.cmake` 契约。

### 验证方法（最小可区分实验）

**C0 探针（前置门；必须能真正区分"编译"与"实例化"两个子项）。**
初稿曾用 Step 8 的 `qml-warm→qml-loaded` + ImageWorkspace stub 对照——那只能量到
"编译+建树合计"与"最大组件的编译占比"，回答不了 qmlcachegen 的上限（lead 2026-11-03
review 修正）。改为**预热引擎上的双次 create 计时**：

1. 临时埋点（跑完即退，Step 8 先例；lead 已批准本次临时埋点）：在测试宿主或临时 main 中，
   对同一 URL 各建一个 `QQmlComponent`，连续 create 多次并用 QPC 逐次计时：
   - 第 1 次 create = 编译 + 实例化；第 2 次起 = 实例化（该组件的编译单元已被引擎缓存）。
   - **差值（第 1 次 − 第 2 次）≈ 该组件的编译子项**。
   - 对 **Main.qml 整体**与**最重的 2-3 个子树**（ImageWorkspace 的 Component 体、
     ComparisonViewport、TabbedInspector、PlayerOsc 中按体积取前二）分别测；
     ImageWorkspace stub 对照（Component 体换 `Item {}`）保留作第二重确认。
2. **偏度对照（必须做，否则数字不可信）**：
   - 重复 5 轮 create，同时记录第 3-5 次的渐近地板——若后续 create 仍在变快，说明暖机
     漂移未收敛，差值包含暖机收益，**只会高估编译子项**（上限代理）。
   - 加一个近零编译对照组件（同 qrc 集内的 `Item {}` 小文件）：其首/次差即纯暖机偏差的
     估计；若该对照差值接近 0，则主测量的差值可信度高。
3. **三档结论门限**（lead 2026-11-03 定）：编译子项 **<20 ms → C2 取消**；
   **20-50 ms → 记录待定**，按迁移成本（构建系统 + 2.9 MB payload + 门禁核对）权衡后
   由 lead 决断；**>50 ms → C2 做**。
   ~~门禁结果（run3 定论）：≈261 ms > 50 档 → C2 确认执行。~~
   **事后修正（同日落幕）**：run3 的 261 ms 被判为 (b) 每引擎首次类型/属性缓存构建，
   cachegen 省不掉；C2 实施后 A/B ~10 ms 并回退。三档门禁本身没错，错的是 C0 探针
  把 (a)+(b) 一起计成了"编译子项"——教训：探针的暖机状态必须只消除目标成本
  （bytecode-only 判别实验才是 (a) 的干净测量）。
4. **备选方案（不采用，记录理由）**：Step 2 式一次性迁移探针（直接建 cachegen 版测完即退）
   更直接，但它在回答"编译占多少"之前就要先付全部构建系统迁移成本，且迁移本身改变资源
   布局、引入混淆变量。**实际定论用的"预热引擎预编译 46 文件后重测 Main"是该思想的轻量版**，
   已由 executor 执行并出数（15.5 ms，见上节）。
5. C2 本体验收（探针通过后）：核对（a）exe 体积增量 ≈ 缓存单元真实大小（证伪 payload
   丢弃）、（b）`qrc:/qml/` URL 全保持、（c）同日 A/B 的 context-ready→qml-loaded 段差。

### 最强反例

**已被实测触发并回退（保留为反例）**：C2 落地后 A/B 段差 ~10 ms（噪声内）、
exe +6.15 MB——bytecode-only 判别实验进一步证明字节码已被消费，(a) 解析+字节码
生成在本树可测 ≈0，首次装载的 ~280 ms 是 (b) 每引擎首次类型/属性缓存构建。
**"编译期缓存"路线对本应用无效**（Step 2 零收益、Step 8 实例化主导、本轮 (a)/(b)
分解，三次确认）。C2 提交 `9fded8d` 已回退，数据留档
`out/verification/c2-cache-hit/`、`out/verification/startup-ab/runs/c2-ab-*.md`。

## 4. 方向②：进一步 QML 懒加载（C3）——(b) 成本唯一证实的压缩手段

### 机制

沿用 Step 3/4 方法：`Loader { active: <flag> || keepActive }` + `Component` 包装 +
`onLoaded: keepActive = true`（首开成本一次性支付、之后常驻），`Loader.item` 经类型化
`readonly property` 视图访问；遵守 Step 4 踩出的两条 Qt 行为（Loader 不压尺寸 → 包装内
`anchors.fill: parent`；positioner 重排帧驱动 → `forceLayout()`）。

### 候选清单（元素数为声明上限，含 Component 体内编译单元；收益按 0.11 ms/对象外推）

| 组件 | 元素数 | 外推收益 ms（**估计**） | 装载即断言 | 结论 |
|---|---|---|---|---|
| NearbyFramesCard | 33 | ~3.6 | 否（5 处断言均在打开流程后） | **候选** |
| FileAssociationDialog | 33 | ~3.6 | 否（未见装载即断言；入口受 context property 门控） | **候选** |
| EmptyReviewView | 25 | ~2.8 | **是**（`emptyReviewView` 装载即查） | 不做（断言面 7 个 objectName，收益低于噪声） |
| VideoTaskTabs | 22 | ~2.4 | **是**（`videoTaskTabs`，L17216） | 不做 |
| ReviewContextMenu | 16 | ~1.8 | 是 | 不做（Step 3 已判定维持急切） |
| IssueNoteDialog | 8 | ~0.9 | **是**（`issueNoteDialog`，3 处装载即查） | 不做（收益远低于噪声） |
| TimelineThumbnailCache | 5（QtObject，1 实例） | ~0 | 否 | **不做**（非 Item、单对象，无收益） |
| ApplicationMenuBar / ActiveSourceStrip / CompareModeBar / ComparisonViewport / PlayerOsc(+TransportBar) / ReviewShortcuts / TabbedInspector 根 | 77～178 | — | **是**（大批 objectName 装载即查） | 不做（Step 8 已证按组件 Loader 化只拿成比例小切片，契约代价不成比例） |

两项候选合计 **≤7.2 ms（估计，不确定度高）**：0.11 ms/对象来自 Step 3 的小样本
（135 对象/15.1 ms），元素数含编译单元，真实实例化成本需逐项实测。

### 契约影响（具体站点）

- NearbyFramesCard：MainQmlContractTests 的 5 处断言（L13852、L13984、L14080、L14171、
  L14318）。**注意 L13852**：该站在 `issueLogPanelVisible=true` 之后、点击诊断按钮**之前**
  就 `findChild("nearbyFramesCard")` 并断言 `visible==false`——Loader 门控必须包含
  `issueLogPanelVisible`（或把该站查找移到点击之后，属测试契约同步修改）。
- FileAssociationDialog：未发现装载即断言；菜单入口在 `fileAssociation` context property
  缺失时隐藏，Loader 化后需保持同一门控语义。
- 两候选均需同步核对 `qmllint` 类型化视图规则（Step 3 先例）。

### 验证方法

同日 A/B（nofile 场景，5 轮 + 1 预热）context-ready→qml-loaded 段差；门限 ≥5 ms 且
MainQmlContractTests + DropConfirmation/ImageWorkspace 相关套件全绿。首开成本单独记录
（首次打开卡片/对话框的时刻不得劣于可感知阈值）。

### 尝试记录与结局（2026-11-03：**受阻关闭，未落地**）

executor 实施后触发暂停约束并关闭（patch 与测试日志留证
`out/verification/c4a-spike/c3-attempt.patch`、`c3-tests{,2}.log`）：

- **实现方案**（与设计第一选项一致，且比设计更进一步）：两个组件 Loader 化，
  `active: issueLogPanelVisible || nearbyFramesCardVisible || keepActive`
  （L13852 断言站的修法选了"门控含 issueLogPanelVisible"——**零测试改动**，
  设计的第二选项"改测试"未采用）；锚定修在 Loader 上（Loader 成为 transport 的兄弟，
  位置锚归 Loader、卡片保自身隐式尺寸——Step 4"Loader 不压尺寸"教训的正确应用）；
  FileAssociationDialog 用"先激活 Loader（同步加载）再 Qt.callLater(open)"保住菜单
  关闭时序。
- **三个分层问题**（"交互组件 Loader 化"比设计预估更深的约束，未来重访入口）：
  1. **兄弟锚定**（已修）：组件从 transport 的兄弟变成 Loader 的子项，锚定/隐式尺寸
     归属改变——Step 4 教训的又一实例；
  2. **代表项生命周期**（未修，回归）：`NearbyFramesCellClickSeeksTheExactFrame-
  ThroughTheCoordinator` 的代表单元格（Repeater delegate）在 Loader 激活时序下
     生命周期与测试预期不符；
  3. **modal 打开流**（未修，回归）：`ModalPopupsOwnTheKeyboardBeforeWorkspace-
     Shortcuts` 的 modal 打开流程受 Loader 同步加载时序影响。
- **判定**：预期 ≤7.2 ms 在 C1 校准的 ±2 ms 噪声底量级且外推不确定度高，
  vs 两个未修交互回归 + 继续迭代成本——**成本/收益不成立，关闭**。
  收益未测（未进入 A/B）：受阻于测试关，不是收益证伪；**若未来重访，入口是
  delegate 生命周期与 modal 打开流两个时序约束的解法，而非收益问题**。

### 最强反例

两项合计段差 <5 ms（噪声底）→ 回退，保留反例；或 Loader 化触发 Step 4 记录的两个 Qt
行为回归（尺寸塌陷/重排不触发）且修平成本超过收益 → 回退。

## 5. 方向③：show() 阻塞段的设备初始化提前/并行（C4，本轮最高价值候选）

### 已核实的架构事实【T1】§3.2/§4

- D3D11 设备由 **Qt 场景图在 `show()` 内**于渲染线程创建（show-enter→sg-initialized
  226.1 ms：RHI 后端选择 + 设备创建 + DXGI 适配器枚举；本机现有 4 个显示适配器，
  含 OrayIddDriver/Parsec/GameViewer 三个虚拟适配器）。
- 设备就绪后 `ComparisonSurface::render()`（渲染线程）经 `QSGRendererInterface` 取
  Device/DeviceContext 交 `GraphicsDeviceBroker::adoptQtDevice`；`ReviewController::canOpen`
  依赖该设备（Step 5 已证：show() 前提交必被拒）。
- Step 5 结论仍成立：**主线程机制拿不到并行**（主线程阻塞在 show() 内）；Step 8 已否
  "把 chrome 挪进 show()"（成本搬家且变多）。
- sg-init 段本轮方差大（中位 220.7～226.2，单轮 max 764）【T1】§2.5，A/B 只能看中位数。

### Qt 6 公开 API 事实（2026-11-03 调研，来源：[QQuickWindow](https://doc.qt.io/qt-6/qquickwindow.html#setGraphicsDevice)、
[QQuickGraphicsDevice](https://doc.qt.io/qt-6/qquickgraphicsdevice.html)、[QRhi](https://doc.qt.io/qt-6/qrhi.html)；
完整记录 `out/verification/startup-b0/qrhi-d3d11-research.md`）

| API | 版本 | 语义 | 用途 |
|---|---|---|---|
| `QQuickWindow::setGraphicsDevice(QQuickGraphicsDevice)` | 6.0 | 场景图"将使用 device 指定的既有设备/物理设备等对象，**而不是创建新的**"；**只能**在场景图初始化前（show() 前）调用 | C4-a 机制本体 |
| `QQuickGraphicsDevice::fromDeviceAndContext(ID3D11Device*, ID3D11DeviceContext*)` | 6.0 | D3D11 专用工厂；**不拥有**原生对象，调用方负责生命周期 | worker 预创建设备的传参 |
| `QQuickGraphicsDevice::fromAdapter(luidLow, luidHigh, featureLevel=0)` | 6.0 | 按 DXGI LUID + 特性级别描述适配器 | C4-b 钉适配器 |
| `QQuickGraphicsDevice::fromRhiAdapter(QRhiAdapter*)` | 6.10 | 等价 D3D 的 fromAdapter；QRhiAdapter 来自 `QRhi::enumerateAdapters()` | 6.11 可用的新适配器路径 |
| `setGraphicsConfiguration` 与采用的交互 | — | 采用既有设备时**配置被忽略**（场景图不控制这些对象的构造） | smoke 的 `preferSoftwareDevice` 在采用路径失效 |

**未找到项（显式记录）**：任务书提到的 `QRhi::DeviceOverrides` 未在 Qt 6 官方文档检索到；
最接近的公开机制即上表 API。不用估计冒充满当。

### 本机实测：D3D11CreateDevice 成本（2026-11-03，机器独占；探针 `measure-d3d11-device.ps1`）

| 变体 | 中位 ms | min | max |
|---|---|---|---|
| hardware-default（D3D 自选适配器） | **175.10** | 174.17 | 178.53 |
| hardware-bgra（Qt Quick 请求的 BGRA 标志） | 176.14 | 174.27 | 188.47 |
| warp-software（对照） | **13.00** | 12.06 | 14.38 |

**事实**：硬件设备创建 ~175 ms，WARP 仅 13 ms——成本在硬件驱动用户态初始化，不在 DXGI
枚举。**推断**：sg-init 226 ms 中 ~175 ms（77%）可被"采用预创建设备"移出 show() 阻塞；
剩余 ~50 ms（swapchain/管线/首帧准备）不在探针覆盖内。**不确定**：Qt RHI 实际创建设备的
标志组合若与探针不同，可省量偏离，以 A/B 段差为终审。

### 候选机制与排序

- **C4-a（主候选）：worker 线程预创建 + setGraphicsDevice 采用。**
  机制：`runtime-create` 之后启动 worker 线程执行 `D3D11CreateDevice`（BGRA 标志，
  不指定适配器或指定 RTX 4090 LUID），与 398 ms 的 QML 装载并行；`surface-bound` 后、
  `show-enter` 前 `window->setGraphicsDevice(QQuickGraphicsDevice::fromDeviceAndContext(...))`。
  预期收益：sg-init 段 **−150 ms 量级（估计，上界 175）**，spawn→exec 791 → ~620（估计）。
- **spike 实测（2026-11-03，executor，`out/verification/c4a-spike/findings.md`）：GO。**
  候选侧 sg-init **39.2 / 39.1 ms**（nofile / onefile）vs T1 基线 ~226 ms → **−187 ms**
  （超 50 ms 门；跨会话指示值）。
- **正式同日交替 A/B（verifier，`out/verification/startup-ab/runs/c4a.md`）：verdict 通过。**
  commit `98299b0`；四对交替（nofile/onefile × r1/r2，顺序交替抵消漂移）：
  show-enter→sg-initialized **−176.2 / −168.9 / −174.7 / −175.4 ms**（中位）；
  spawn→exec **−177.0 / −163.6 / −172.6 / −202.9**；首帧 kind 8 **−171.2 / −203.0**。
  机制直接证据（DVS_C4A_TRACE=1 零失败轨迹：预创建成功且 show 前就绪，非静默回退）；
  功能复验全过（单源/双源 side/双源 diff 的 all_d3d11va=true、零 fallback、对比/热力图
  渲染正常、0 丢弃）；受影响测试 185/185 + format-check 通过；exe 仅 +3 KB。
- **预测对表（architect 预登记核对）**：设计预测 sg-init −150 ms 量级（上界 175），
  实测 −174 中位——落在预登记的 −100～−220 ms 带内，且残段 ~50-56 ms 与
  "226 ≈ 175 设备创建 + ~50 swapchain/管线"的分解吻合。**预测成立。**
  用户可见面：窗口出现时刻基本不变（句柄在 show-enter 即存在），收益落在**可交互时点**
  与**首帧**——「可见但空白」窗口期缩短 ~170-200 ms。
- **C4-b（C4-a 附带项，不单独实施）：适配器钉定。** 用 `fromAdapter`/`fromRhiAdapter`
  指定硬件适配器 LUID，避开场景图自选。预期收益个位数 ms（估计，不确定度高）：
  本节 D3D11CreateDevice 实测（hardware-default 175.1 vs warp 13.0）显示成本在驱动
  初始化而非枚举，虚拟适配器放大假设得不到支持。spike 中 D3D 自选即落到 RTX 4090，
  钉定无额外收益证据。
- **C4-c 接受成本 + splash 覆盖**（现状兜底）。

### 成本/风险（C4-a 是设备生命周期架构改动，实施前需 lead 专项批准）

**lead 2026-11-03 代码级核实的三条事实（承重代码核对）：**

1. `configureGraphicsBackend()` 只用**静态** `QQuickWindow::setGraphicsApi(Direct3D11)`
   + 环境变量（QSG_NO_VSYNC、QT_QPA_UPDATE_IDLE_TIME、QT_QUICK_CONTROLS_STYLE）——
   这些**不受** setGraphicsDevice 采用影响，"配置被忽略"的坑比预想小。
2. 但 `DesktopApplication.cpp` L558-561 确有 `QQuickGraphicsConfiguration`：
   `setPreferSoftwareDevice(preferSoftwareDevice)` + **`setDepthBufferFor2D(true)`**。
   采用路径下整份配置被忽略 → ① smoke 的 WARP 失效（采用必须真实会话专属）；
   ② **depthBufferFor2D 在采用路径被静默丢弃**。本应用无 Qt 3D 内容，大概率无视觉影响，
   但 MultiEffect/图层效果路径需在真实会话验证——这是 spike 的**功能验证项**，不是纯计时项。
3. `bindGraphicsBackendOnRenderThread` 经 QSGRendererInterface 取 Device/DeviceContext 交
   `broker.adoptQtDevice`——采用后该路径取到的就是预创建设备，broker 逻辑不变
   （播放路径共用设备的接缝不变，变的只是设备来源）。

**其余风险：**

- **设备标志必须匹配 Qt RHI 的期望**：至少 BGRA_SUPPORT（探针已含）；若 Qt 内部还请求
  其他标志（未文档化），采用后可能出现渲染异常——这是最强技术风险，必须先用最小 spike 验证。
- **生命周期**：`QQuickGraphicsDevice` 不拥有原生对象，设备/上下文必须在场景图初始化前
  有效、`releaseSceneGraph()` 之后才释放（lead 授信条件：必须比 QQuickWindow 与场景图
  释放活得更久）；设备丢失（TDR）路径当前由 Qt 自建设备时的行为处理，采用后由应用负责，
  需核对 `sceneGraphInvalidated`/重初始化路径。
- **D3D11VA 播放路径**：broker 采纳的对象从"Qt 自建设备"变为"应用预创建设备"，
  接缝不变但设备来源变；Step 6 的租约/代际/回退语义与 `ComparisonSurfaceTests` 需全量复核。
- 并行度不确定：175 ms 落在 398 ms QML 窗口内，但 worker 启动延迟、页缓存竞争、
  驱动初始化与 QML 编译的 CPU 争用可能缩水收益。

### 契约影响

`ComparisonSurfaceTests`（设备/表面绑定）、`ui.StartupSplashTests`（撤销时机与设备就绪
的相对关系）、app 冒烟（带文件启动路径）、`ReviewController` 的 `canOpen/graphicsReady`
门、Step 6 式 D3D11VA 回退观测。冒烟与 `-Test` 套件中所有走真实渲染路径的用例。
**smoke 模式零改动**（采用路径不进入 smoke）。

### 验证方法（最小可区分实验）

**先做最小 spike，不铺开**（lead 2026-11-03 授信条件）：仅改 `DesktopApplication`——
`context-ready` 后启动 worker 执行 `D3D11CreateDevice`（BGRA 标志），show() 前
`setGraphicsDevice(QQuickGraphicsDevice::fromDeviceAndContext(...))`；**真实会话专属，
smoke 路径零改动；创建失败/未就绪则静默回退原路径**。
- 计时判定：同日 A/B 的 show-enter→sg-initialized 段差（预期 −150 ms 量级）+
  spawn→exec；首帧层统一 `-PostWindowGraceMs 2500`。
- **功能判定（smoke 覆盖不到采用路径，必须真实会话）**：verifier 用 `--ui-performance`
  真实会话跑开箱 + 播放 + seek；观测 D3D11VA backend/fallbackReason（Step 6 方法：
  临时打印 + 跑完即退）；记录 depthBufferFor2D 丢失下的渲染正确性
  （比较模式/效果/热力图）。
- spike 通过（段差可归因 + 功能无回退）才进入契约/风险全面整改；spike 失败即关闭 C4-a，
  保留反例。

### 最强反例

- Qt RHI 对自建设备的标志/状态有未文档化要求，采用后首帧或播放回归且修不平 → 关闭。
- sg-init 段差 <50 ms：说明 226 ms 中设备创建占比远小于探针推断（例如 Qt 路径的设备
  创建与探针不同或被其他成本主导），并行化无意义 → 关闭。
- 收益存在但触发 D3D11VA 回退/seek 门禁回退 → 按播放路径优先原则回退。

## 6. 方向④：FFmpeg DLL 延迟加载（C5）——**不做（附条件）**

### 机制与实测依据【T1】§3.4

四个 FFmpeg DLL（avcodec-62 13.5 MB / avformat-62 2.5 MB / swscale-9 1.0 MB /
avutil-60 0.9 MB）经导入库在进程装载期加载（avformat 在先，连带拉入其余）。
产品态探针（预载 exe 导入集、独立新进程、QPC 只包 LoadLibraryW、5 轮热缓存）：
**avformat 行 1.66～1.89 ms 中位**，即 /DELAYLOAD 的热缓存可省上限 ≈1.9 ms。

### 结论

**低于 ±5 ms 噪声底，单独做不成立**（lead 2026-11-03 指示降级）。改动面却很大：
`src/media_ffmpeg` 20+ 个编译单元的导入点、测试 exe 同样链接 FFmpeg、
DELAYLOAD 的失败处理与打包门禁（`cmake/VerifyPackageStage.cmake` 已列
avcodec-62.dll/avformat-62.dll）。**不做**。

### 附带条件（证伪/重估条件）

冷启动协议建立后复测：13.5 MB avcodec 在冷缓存下的装载可能数倍于热缓存；
若冷缓存实测 >20 ms 且冷启动进入本轮范围，重估 C5。验证口径：spawn→runDesktop-enter
段差（verifier 已确认会重点看该段）。

## 7. 新候选：Controls 风格链 worker 预热（C1）

### 机制【T1】§3.4 附带观察

Controls 基座与 Basic 风格插件链（Qt6QuickControls2 / Impl / Templates2 /
Qt6QuickControls2Basic / BasicStyleImpl，共 ~2.3 MB）**不在 exe 导入表**，由 Qt 在
Main.qml 首次实例化 Controls 派生类型时于 `engine->load()` 内按需加载
（chrome 派生自 Controls：VcsToolButton→ToolButton、ReviewActionButton→Button；
26 个 QML import QtQuick.Controls）。候选：在 `context-ready` 之后用 worker 线程
`QLibrary` 预载该链，主线程首次实例化时命中缓存。风格选择本身已钉死 Basic
（`QT_QUICK_CONTROLS_STYLE`，GraphicsBackend.cpp），"换轻量风格"已是最优状态、
不是候选（lead 2026-11-03 指示）。

### 预期收益

≤6.6 ms（产品态探针中位：Basic 6.63 + BasicStyleImpl 6.66，含连带基座/模板插件与
静态初始化）。**不确定度**：isolated 探针数字；真实收益取决于预载与主线程的并行度
（加载程序锁、页缓存竞争），可能接近 0。

### 实测结果（2026-11-03 同日交替 A/B，verifier：`out/verification/startup-ab/runs/c1.md`）：**verdict 失败，回退**

候选 `7f7cb58`（context-ready 后 worker QLibrary 预载 Controls 基座 + Basic 链 5 库；
DVS_C1_TRACE 证实 5 库全预载——机制确已运行）。四对交替 A/B 的
context-ready→qml-loaded 段差**一致为正**：**+7.0 / +4.7 / +3.8 / +7.6 ms**（候选更慢）。
预期的 ≤6.6 ms 节省未出现，反而出现与 worker 预载开销相当的小回归。

- **预测对表**：预测"≤6.6 ms 节省（不确定度：可能接近 0）"——落在预测的无效分支，
  且附带小额回归。机制运行但收益不存在：顺序循环的热缓存下 OS 已缓存风格库，
  按需装载成本不在该段可回截范围内；worker 与 QML 装载的资源竞争抵消了残余收益。
- **副产（噪声底校准，对 C3 解读有用）**：该段基线侧跨对稳定性 ±0.5~2.1 ms，
  候选侧 ±1.4~2.1 ms；本次 +4~8 ms 高于噪声——是真实效应。**该段 <5 ms 量级的声称
  应从严解读**（C3 的 ≤7.2 ms 预测在噪声底之上，可测量但余量不大）。
- **处置**：按设计 §7 证伪条件（段差 <5 ms 或负收益）**回退 C1**（revert `7f7cb58`）；
  C4-a 已验收收益不受影响。测试面 6/6、format-check 通过、40 次启动全部有效。

### 成本/风险

QLibrary 预载与 Qt 内部风格加载的交互（引用计数、卸载时序、线程安全）；若插件的静态
初始化不可重入或与 Qt 期望的加载线程耦合，可能引入难以归因的启动期故障。
零契约、零打包影响。

### 契约影响

无（纯运行期加载时机；无 URL/接口变化）。

### 验证方法

同日 A/B 的 context-ready→qml-loaded 段差；同时作为**噪声底校准**：若 C1 的段差
<5 ms，说明该段当前噪声底 ≥5 ms，C2/C3 的门限应相应上调解读。

### 最强反例

段差 <5 ms → 回退（噪声吞没）；或预载后偶发启动失败/样式异常 → 立即回退
（QLibrary 与 Qt 插件加载的交互未文档化，风险不可控时不以 6.6 ms 冒险）。

## 8. 明确不做（附证据，避免重复调查）

| 候选 | 不做依据 |
|---|---|
| 换轻量 Controls 风格 | 已钉 Basic（GraphicsBackend.cpp 注释：Windows 原生风格拒绝定制并每帧重试样式图像）；26 文件 import Controls，chrome 派生自 Controls 类型 |
| 启动请求提前到 show() 前 | Step 5 架构性取消：canOpen 依赖 sg-init 创建的设备；主线程机制拿不到并行 |
| worker 侧媒体预探测 | Step 10：打开本身仅 ~42.7 ms，预探测上限 <1%，缓存语义是新正确性面 |
| applyWindowsNativeChrome 移到 show() 后 | Step 8 同日 A/B 否决：成本搬入 show() 且变多（+46～67 vs −22），窗口出现更晚 |
| shell 注册同步化 | Step 8 已改 jthread（现测线程派生 0.1 ms） |
| TimelineThumbnailCache 懒加载 | QtObject 单对象，无实例化收益 |

## 9. 缺口与回填计划

1. **Avidemux 同机对照数字：已回填（§10，2026-11-03）**。两个口径（窗口出现 / 可交互）
   与保留意见见 §10；"媲美"终判以优化后复测为准。
2. **QRhi/D3D11 外部技术证据：已完成回填（2026-11-03，architect 自行检索，
   lead 指派）**：API 事实与 `QRhi::DeviceOverrides` 未找到的记录见
   `out/verification/startup-b0/qrhi-d3d11-research.md` 与本文 §5。C4 已从条件式
   改为主候选（C4-a）+ 附带项（C4-b）。
3. **方向①（预编译）已关闭（2026-11-03 终局）**：C2 落地 A/B ~10 ms（噪声内）→
   bytecode-only 判别实验证明字节码被消费但首次装载大头是 (b) 每引擎首次类型/属性
   缓存构建（cachegen 只消除 (a)≈0）→ C2 回退（revert 9fded8d），Step 2/8 结论
   第三次确认。(a)/(b) 分解见 §3，它是本轮机制产出：QML 段唯一证实压缩手段是懒加载。
4. **C1 已回退（2026-11-03）**：目标段一致 +3.8~+7.6 ms 回归（机制运行但收益不存在）；
   副产为该段噪声底校准（基线跨对 ±0.5~2.1 ms，候选 +4~8 ms 高于噪声）。
5. **C3 受阻关闭（2026-11-03）**：Loader 化实现触到三层交互约束（兄弟锚定已修 /
   代表项生命周期 / modal 打开流未修），两个回归未平 + 预期收益在噪声底量级 →
   成本/收益不成立，未落地、收益未测（非证伪）。留证
   `out/verification/c4a-spike/c3-attempt.patch`；重访入口见 §4。
5. **冷启动未测**：全部数字为热缓存；C5 的重估条件依赖它。
6. **【T1】§2.4 未解释项**：QML 段跨月 560.6→398.4 与 QML 总量增长方向相反，
   未重建 v2.1.0 exe 做同日对照；C2 的收益估计因此只以 C0 探针为准。
7. **sg-init 方差**：单轮 max 764 ms 未复现未归因；A/B 判据只用中位数。
8. ~~**C4-a 的 Qt RHI 标志组合未知**~~ **已由 A/B + 功能复验解决（2026-11-03）**：
   BGRA|VIDEO_SUPPORT + FL11.0 注入被 QRhi 接受，D3D11VA 全保持、对比/热力图渲染正常、
   零软解回退；depthBufferFor2D 丢失无可见影响（diff 模式渲染验证通过）。

## 10. Avidemux 同机对照（2026-11-03 回填，task-2）

来源：`out/verification/avidemux-baseline/avidemux-nofile-20261103-085738/summary.{json,md}`。
对象：官方 2.8.1 win64 **Qt 5.12.5** 构建（安装包 SHA256 `dd962bc7…`，avidemux.exe
`2102859a…`，2022-09-17），`--portable`（非便携模式本机 assert 退出——日志目录写入失败，
不改构建身份），nofile，热缓存，5/5 有效轮，同协议外部层、同机、4 适配器同口径、
后台负载与 T1 窗口一致。

| 口径 | Avidemux 2.8.1 | CompareStation（b1-rebind，同日协议） | 差 |
|---|---|---|---|
| spawn → 窗口出现（外部 1 ms 轮询） | **327.6 / 355.9** | **477.3 / 479.3** | Avidemux 快 ~150 ms（−31%） |
| spawn → 可交互（事件循环/首帧） | **≈830–1130（区间估计）** | 791.0（exec，无文件）/ 866.1（kind 8，带文件） | 大致持平，CompareStation 不落后 |

**必须一并记录的保留意见（researcher 一手证据）：**

1. Avidemux 窗口句柄出现后仍有 ~0.5–0.8 s 插件装载（DXVA2 探测 ~294 ms + 80 个视频滤镜，
   有一手启动日志证据）才进事件循环——**句柄出现 ≠ 可交互**；CompareStation 的重活在
   窗口出现之前（QML 398 + 设备 226）。两个口径必须分列，"媲美"的判读取决于用户感知的
   是哪一个。
2. Avidemux 的"可交互"为区间估计（其插件段无中位数据，只有区间观测），不是同规格中位/P95。
3. **本轮优化会改变本表结论**：C4-a 已落地并验证（commit `98299b0`）——同日 A/B
   spawn→exec **−164～−203 ms**（中位 −177）、首帧 kind 8 −171～−203 ms，
   即 CompareStation 可交互时点 ~791 → **~614-630 ms**、首帧提交 ~866 → **~663-695 ms**，
   **两个口径均已反超 Avidemux 的可交互区间（≈830-1130 ms）**；窗口出现口径
   （~477 vs 327.6）仍落后 ~150 ms（句柄在 show-enter 即出现，C4-a 不改变它）。
   最终判读以 lead 的 task-6 复测/汇总为准，本表数字是 2026-11-03 同日 A/B 实测。

"媲美"判读（供 lead 最终报告引用）：**可交互口径已反超（实测）**——C4-a 落地后
CompareStation spawn→exec ~614-630 ms、首帧提交 ~663-695 ms，对比 Avidemux 的可交互
区间 ≈830-1130 ms；**窗口出现口径仍落后 ~150 ms**（477 vs 327.6；句柄在 show-enter
即出现，属架构特性而非未优化）。若要把窗口出现口径也反超，剩余杠杆在 QML 段
（(b) 类型构建 ~260 ms，只有懒加载能压）与 show 前 chrome（winId 24 ms）。
**最终判读以 lead 的 task-6 汇总为准。**

## 11. 执行顺序与证伪条件汇总

| 顺序 | 候选 | 证伪条件（触发即回退并留反例） | 负责 |
|---|---|---|---|
| 0 | C2 回退（git revert 9fded8d；方向①已关闭，反例数据留档） | — | executor |
| 1 | C4-a 最小 spike | （已完成：GO；正式 A/B 通过，−174 ms 中位） | — |
| 2 | C4-a 全面整改（spike 通过 + lead 专项批准后） | D3D11VA 回退 / seek P95 回退 / 设备丢失路径故障 | **已落地 98299b0，A/B 通过** |
| 3 | C1 风格链预热 | 段差 <5 ms 或启动期故障 | **已回退**（A/B 一致 +3.8~+7.6 ms 回归，7f7cb58 revert） |
| 4 | C3 两个懒加载候选 | 合计段差 <5 ms / Step 4 式 Qt 行为回归 / 契约风险超两处测试站点 | **受阻关闭未落地**（两个交互回归未修：delegate 生命周期 + modal 流；收益未测非证伪） |
| 附带 | C4-b 适配器钉定（随 C4-a） | 段差不可归因 | executor + verifier |
| — | C5 FFmpeg 延迟加载 | **不做**；冷启动复测 >20 ms 才重估 | — |

每候选的验证都走：同日交替 A/B（基线 exe = `out/verification/startup-ab/baseline/`，
两个场景，需要首帧层时统一 `-PostWindowGraceMs 2500`）+ 受影响测试
（启动横跨 UI/图形/媒体时覆盖 `ui.MainQmlContractTests`、`ui.StartupSplashTests`、
app 冒烟）+ format-check/lint。
