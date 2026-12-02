## 会话状态（2026-12-02，UI 精修第十八批：补上"第三块面"的证据，并把状态栏预留行用起来）

- 本批比前三批小，且明确记录它**不是**一个结构改动：①给证据用例补上**检查器停靠态**的整窗截图与几何
  （此前画布、命令带、底栏都有证据，检查器/侧栏没有）；②把图片状态栏里**预先留出的读数行**在
  "单图、无取样"时用来显示指针手势提示（那行原本是空的，而提示此前挤在上面的提示带里、宽度 < 1120 时
  被隐藏，且缺"右键取色"）。
- **检查器实测（新证据，供下一批用）**：停靠时 **288×794**（占窗宽 20.0 %、窗口面积 17.6 %），
  位于 y=76（= 身份轨 36 + 命令栏 40），画布随之从 1412 缩到 1124 宽。
  面板自身：背景 `#252525`、墨迹 19.6 %、平均 luma 44.6（p90 59）、>100 luma 的像素 2.6 %；
  **顶部 400 px 内有四条 34–40 px 的整宽实心块**（墨迹 84–89 %），标签带本身墨迹 53.8 %。
  也就是说打开检查器时，窗口右侧是一条**密度明显高于其余 chrome** 的竖带——这是下一批"降低辅助面板
  视觉权重"的直接靶子（要先区分：哪几条实心块是选中态、哪几条是分段控件）。
- **状态栏改动**：`imageStatusGestureHint` 进 `statusDetails` 行，条件 = 无单侧取样、无成对取样、无错误；
  取样或报错出现时立即让位（那行本来就是为读数预留的，所以画布不会因提示出现/消失而重排）。
  量出的差：提示带右端墨迹 1104 → 404（提示带不再被一条长提示占住），提示文字在所有宽度可见。
- **证据**：`out/verification/ui-design-20261202/inspector-evidence/`（13 张 + `chrome-geometry.txt`，
  含 `videoInspector1440.tabbedInspector` 与画布的 w/h/x/y）、`statusbar/`（状态栏前后）。
- **验证**：QML 格式/lint 通过；证据用例、`ui.ImageWorkspaceManual` 通过；`-TestGroup Ui` 见同日记录；
  `binding_loops=0`。
- **一次环境抖动（记录以免误判）**：13:10 的全量 UI 组红在 3 项——`ImageWorkspaceManual` 的两条
  （右键芯片开菜单 / 错误句 tooltip）与 `RoiTripletStrip` 的像素用例、`ViewportPixelScale` 的指针用例。
  把本批 QML 改动 stash 掉后**同样失败**，说明与本批无关；随后在机器空闲时单独重跑：
  `ImageWorkspaceManual` **87/0**、另两项 **2/2 通过**。三条失败都属于"需要真实窗口/弹层/像素"的用例，
  当时的前台被浏览器等程序占用（`Get-Process` 可见多个前台窗口）。**结论**：这一类红按 D-034/D-035 的
  口径视为负载/焦点抖动，需在空闲时复跑，不得当作产品回归，也不得当作已验收。
- **未验证**：手势提示在"单图空闲"状态的实际观感（宿主没有该状态，只有生产单图会话才有）；
  检查器四条实心块各是什么、能否降权——需要先看真实截图，属下一批。
## 会话状态（2026-12-02，UI 精修第十七批：图片命令面板也变两条带——先量后改，画布再 +41）

- 承接第十六批。改前实测（真实应用、宽屏 1442×931、两张 1920×1080 PNG）：身份轨（36）已用满两端，
  但**会话命令行只用了 452 px（31 % 宽度，右侧空 989 px）**、**模式行用 969 px（67 %）**。
  也就是说 40 px 高的第二条带里，只有不到三分之一的宽度有内容。
- 实改（UX-16）：把**会话命令行搬进身份轨**，放在任务标签与 A/B 卡之间的右侧区间
  （`sourceRow` 从 Column 子项改为面板子项，宽 = 自身按钮内容宽 + 24，右锚到 A/B 卡左侧 8 px），
  面板因此变成 **身份轨 36 + 模式行 40 = 76**，与视频工作区**完全相同**的解剖。
  - 紧凑档不变（76）：紧凑档本就把命令流重新挂进模式行，轨道只剩标签与 A/B 卡。
  - `flow.width` 改为在两档都由自身内容推导（原紧凑档的 `compactContentWidth` 更名 `contentWidth`），
    避免"Flow 宽度 ← 隐式宽度 ← 换行"的老绑定环；`leftMargin: 24 + fileRow.width` 的紧凑档契约不变。
  - 轨道带内三个聚类：任务标签（占余宽、可滚动）｜会话命令（内容宽）｜A/B 卡（内容宽、贴右端）。
- **实测量出的改后**（同机同素材同窗口）：
  - 面板 **117 → 76**（宿主几何 117/76 与生产一致），舞台 **657 → 698**；
  - 生产宽屏截图身份轨一行墨迹 **29.1 %**，连通段为 标签(21..238)｜命令按钮(569..988)｜A/B 卡(1035..1420)；
  - 两批累计（对第十六批之前）：图片命令面板 **149 → 76（−73）**，画布 **617 → 690（+73）**；
    紧凑档面板 108 → 76（−32），舞台顶边上移 32（真实截图实测）。
- **证据**：`out/verification/ui-design-20261202/image-rail2/`（宿主 12 张 + 几何）、
  `real-after/image-pair-rail2.png`（生产宽屏，1442×925）、`real-after/image-pair-fit.png`（生产紧凑）、
  `real-baseline/image-pair-fit.png`（改前）。
- **量具问题在本工作区已消失**：由于轨道高度与标签是否存在无关，宿主与生产现在读到同一个 76；
  上一批记录的"宿主反向读数"只剩视频工作区仍存在（视频标签条仍未进宿主）。
- **验证**：QML 格式/lint 通过；`binding_loops=0`；证据用例、`ui.ImageWorkspaceManual` 通过；
  `-TestGroup Ui` 见同日记录。
- **未验证**：人工目视（三聚类同排是否过密、命令组与 A/B 卡是否应当互换位置）；编辑态下的轨内观感；
  多标签（≥3）时标签被压缩到多窄才够用。
## 会话状态（2026-12-02，UI 精修第十六批：图片工作区也换成身份轨，命令面板 149→117）

- 承接上一批（视频 UX-14 身份轨）。本批把同一套解剖搬到图片工作区：**任务标签**（36 px 行）与
  **A/B 源身份条**（32 px 行）原本一上一下各占一行，中间还夹着"会话命令"40 + "模式"40 两条，
  生产实际是 **4 条带 149 px**；改成"标签在左、A/B 卡在右"的 36 px 身份轨后，面板 **149 → 117**，
  画布 **617 → 649**（+32）。
- 量出的改前问题（图片命令面板，生产状态）：
  - 第 1 行会话命令内容约 526 px（**37 %** 宽度）、A/B 身份条约 500 px（**35 %**），右半在每种状态下都空着；
  - 四条带里只有两条真正承载主要任务（模式行 65 %、会话命令 37 %），身份信息却被单独发了一条带。
- 实改（UX-15）：
  - `ImageWorkspace.qml` 根新增 `imageTabsVisible / identityRailHeight (=Theme.barRowHeightMin) /
    identityChipSpaceLimit / identityTabReserve`；`ImageTaskTabs` 与 `imageSourceStrip` 移出 Column，
    成为面板的顶边子项：标签占左并让出芯片所需宽度（列表可滚动），A/B 卡收右端、在 36 px 带内居中；
    Column 首位改为 `imageIdentityRailSpacer`（同高占位），面板高度仍由 `commandColumn.implicitHeight`
    一处推导；轨道底部一条整宽 hairline 收边。
  - 紧凑档同样受益：面板 **108 → 76**，且身份卡不再单独吃一行（§10.3 的"A/B 身份不得消失"不变）。
  - **打破一处潜在绑定环**：`compactChipSpace` 原先读 `imageSourceStrip.width`，而轨道里条宽反过来由
    卡片推出；现在上限改为根上的 `identityChipSpaceLimit`（面板宽 − 内缩 − 有标签时才扣的 280）。
- **真实应用实测（生产真值，非契约宿主）**：
  - 紧凑档（本机窗口 962×671、含标签条、两张 1920×1080 PNG）：面板 **108 → 76**，舞台顶边上移
    **56 物理 px = 32 逻辑 px**（`image-pair-fit.png` 前/后，同一窗口尺寸 1684×1174 物理）。
  - 宽屏档（最大化 1442×931）：身份轨实测**标签位于 x=21..240、A/B 卡位于 x=1035..1420，同一条 36 px 带**；
    面板解析值 117（149 − 32）。
- **量具偏差（与上批同源，需持续注意）**：契约宿主没有图片任务宿主，所以它的截图**没有图片标签条**；
  改前宿主读数 113、改后 117（+4），而生产是 149 → 117（−32）。**宿主与产品在这一项上方向相反**，
  因此本批结论以真实应用截图为准，宿主几何只作回归见证。下一步应先补"证据宿主带标签条"这件事。
- **验证**：QML 格式/lint 通过；`binding_loops=0`；`ui.ImageWorkspaceManual`（含改写后的身份轨契约）
  通过；证据用例通过；`-TestGroup Ui` 见同日记录。
- **未验证**：人工目视（轨道里"标签 + A/B 卡"两端是否读得顺、A/B 卡贴右端是否拥挤）；图片工作区
  **编辑态**在轨道下的观感（编辑 ribbon 仍是独立一行）；宽屏档真实应用改前截图未抓（改前值由代码与
  紧凑档实测共同推出 149）。
- **同日追加：视频画布的画框降权（本轮第二处、独立改动）**。`Theme.stageDivider` 原为 `#bfd8e2f2`
  （75 % alpha），被 `ComparisonViewport` 用来给每个源面板画**整圈 1 px 边框**；实测它是整窗**最亮的
  结构线**：真实视频截图（1442×931）里画框顶/底行 luma **170 / 159**，比任何 chrome 文字都亮，而且描的是
  **画面**而不是控件。改为 `#4dd8e2f2`（30 %，luma ≈ 80）后：同一截图同一位置 **81.7**（−52 %），
  且 `ui_lines.py` 的"结构亮线"计数从 2 条降为 **0 条**——画面自己的高光（约 1.07 % 像素 >140）成为最亮
  内容。两块面板各画 1 px 边，**接缝仍是 2 px**、仍是画布上最强的一条线，分屏依旧读得出边界；
  图片工作区的画框本来就是 `Theme.border`（luma ≈ 54），两侧现在用同一种"细框语言"。
  改动只动一个令牌值（`VcsTheme.js`），令牌不在高对比映射表内（保持产品色）。
  验证：QML 格式/lint 通过；像素/主题相关套件 **122/122 通过**（`ViewportPixelScale*`、
  `ComparisonSurface*`、`theme`、证据用例）；**未验证人工目视**（画框降权后分屏边界是否仍够清楚）。
## 会话状态（2026-12-02，UI 精修第十五批：视频"身份轨"——任务标签与源芯片合成一排，画布 +40 px）

- **本批换轴向**。前十四批集中在令牌、圆角、字号、内边距，实改 6 处、负面结论 6 条，视觉可感知收益
  接近零；业主本轮明确要求改回"宏观构图优先"。因此本批只做一件结构改动，并按目标的优先条目取题：
  ①整体构图/视觉重心/空间利用率、③降低非必要辅助 chrome 的视觉权重、④跨工作区统一、⑤按实际空间自适应。
- **先修量具（这是本批最重要的一半）**：`out/verification/ui-*.png` 全部来自契约宿主，而宿主没有
  `videoTaskHost`，所以**截图里没有任务标签条**；真实应用只要打开视频就有那条 36 px 的标签带。
  也就是说此前所有以这些截图做的"比例"结论都少了 36 px 顶部 chrome，且没有真实解码画面。
  新增 `out/verification/ui-design-20261202/grab-app-window.ps1`：启动 `CompareStation.exe` 打开真实
  素材 → `PrintWindow(PW_RENDERFULLCONTENT)` 抓客户区 → 关闭。得到与产品一致的整窗截图
  （标签条、真画面、真底栏都在），并顺带记录窗口尺寸与是否走了屏幕拷贝回退。
- **量出的改前构图**（真实应用 1442×931 逻辑、DPR 1.75、两段 1080p60、最大化）：
  顶部 chrome = 标题 40 + 菜单 30 + 标签 36 + 命令栏 40 + 源条 40 = 186；画布 544（**58.4 %**）；底栏 197。
  逐行墨迹：标签行 **12.9 %，右侧空 1137 px**；源条行 **27.7 %** —— 两条带各自左对齐、各自空掉右半，
  却合计占掉 76 px 高度。这是"多个工程功能组件叠在一起"最直接的一处：两个最空的带花掉了最贵的尺寸。
- **实改（UX-14 身份轨）**：
  - `ActiveSourceStrip.qml`：新增 `bandHeight`（宿主给的带高）、`chipWidthCap`（宿主给的芯片宽度上限）、
    `trailingControlsWidth`、`rowContentWidth`（自身内容宽度，供宿主精确分配），芯片 32 px 在带内居中。
  - `Main.qml`：新增 `identityRailVisible / identityRailHeight / identityRailTabReserve /
    identityRailChipWidthCap / identityRailCompactChips`；标签条与源条同占 y=0 的 36 px 轨道
    （标签占左、芯片收右端、标签宽度让出芯片所需并可横向滚动），命令栏改为**整行**（两档一致）；
    `videoChromeHeight` = 轨道 + 命令栏，四处锚点不再单独叠加标签高度。
  - 自适应规则：芯片按内容取 128–280；轨道放不下时先降 `chipWidthCap`，低于 128 才退回紧凑档
    52 px 字母点芯片（此时名字进 tooltip，行为与紧凑档完全一致）。
- **量出的改后**（同机同素材同窗口）：画布 **544 → 584（+40 px，58.4 % → 62.7 %）**；顶部 chrome
  **3 行 → 2 行**；同一行墨迹 **12.9 %（右空 1137）→ 41.6 %（右空 19）**；紧凑档命令栏
  **689 → 960**（原先进紧凑档反而更挤）。图片工作区、底栏、状态栏内部行数**未改**。
- **证据**：
  - 真实应用前后：`out/verification/ui-design-20261202/real-baseline/video-2source-max.png`
    → `real-after/video-2source-max.png`（同尺寸 2524×1629 物理、DPR 1.75），
    最终代码复抓 `real-after/video-2source-max-final.png`（2164×1397 = 1443×931 逻辑、DPR 1.5，
    画布起点同为 147）——**两次抓图的物理尺寸会随当时的显示缩放变化，比较前必须按实际 DPR 归一**
    （脚本把窗口矩形写进同名 `.json`，先看尺寸再定量）。
  - 人工review 入口（一张页面对照两张整窗图 + 差值表）：`out/verification/ui-design-20261202/review-ux14.html`
  - 契约见证：`out/verification/ui-current-20261202/`（改前）与 `ui-design-20261202/rail-after/`（改后），
    两目录同名 12 张 + `chrome-geometry.txt`：`activeSourceStrip h 40→36 / x 0→720.1`、
    `compareModeBar y 0/40→36、w 689→1440`。
- **契约用例的变更（明确记录，不是"改测试让它绿"）**：`CompactTierMergesVideoSourceStripAndModeBar`
  改名为 `CompactTierCollapsesSourceChipsIntoTheIdentityRail`，把"宽屏堆两行 / 紧凑档合成一行"的旧契约
  换成"两档都是身份轨 + 整行命令栏"；UX-13 S4 的功能断言（紧凑档字母点芯片 + tooltip、四项任务标签、
  更多菜单折叠项、成对按钮与按住看 GT 留在行上）**一条未删**。`Layout.cpp` 里源条高度 40 → 36。
  证据用例的两段宽/紧凑见证同步改为轨道契约（新增"芯片收右端""命令栏占满整行""轨道不与命令栏重叠"三条）。
- **验证范围**：QML 格式/lint 通过；`format-check-changed` 3/3 干净；`format-check` 全量 477 文件干净；
  **`-TestGroup Ui` 765/765 通过（最终代码，exit 0，753 s；先前一次 765/765 亦通过）**；
  `ui.active_source_strip` 的 **8 个样式×DPI 变体（Basic/Windows × 1/1.25/1.5/2）全通过**；
  `-TestGroup Build`（质量与文档门禁 20 项）全通过；证据用例在 `binding_loops=0` 下通过，几何读到
  `activeSourceStrip h=36 / x=720.1 / y=0`、`compareModeBar y=36 / w=1440`（1440×900），
  `960×640` 下 `strip w=259 / x=701 / y=0`、`bar w=960 / y=36`。
  未跑：非 UI 层全量、硬件组、`-FullMatrix`（该改动只碰 `Main.qml` 与 `ActiveSourceStrip.qml`，
  后者的全部样式/DPI 变体已单独跑过）。
- **一处必须读懂的差异（量具不是产品）**：契约宿主没有任务宿主，所以它的截图里**没有标签条**。改前紧凑档
  在宿主里是"芯片与命令栏共用一行 40 px"（视口 y=46 / h=417）；改后统一成"身份轨 36 + 命令栏 40"
  （视口 y=86 / h=377）。**这是宿主里少了那 36 px 标签条造成的**，不是产品回归：真实应用两档都带标签条，
  改前紧凑档顶部 = 36 + 40 = 76，改后 = 36 + 40 = 76（不变），宽屏档 116 → 76（−40）。
  量化口径因此分成两条：**真实应用截图证据用于宽屏档比例**；**宿主几何只用于回归与紧凑档**。
- **一次环境抖动（记录以免误判）**：`CompactTierCollapsesSourceChipsIntoTheIdentityRail` 在 10:57 的一次
  运行里失败于"compactChrome 应为 false"，诊断行自报 `window 1155x775 at DPR 1.25`——当时该进程看到的
  桌面只有 1444×969 物理（DPR 从 1.75 变成 1.25），窗口被系统夹到 1155×775，宽屏档前提不成立；
  显示器状态恢复后单独重跑 **1/1 通过**。用例自身的 tier 诊断行就是为了这种情况写的，保留不改。
- **仍未验证**：人工目视（业主需要看图判断三条：标签与芯片同排是否读得顺、命令栏整行是否过宽、
  芯片贴右端是否让右上角显得局促）；**紧凑档真实截图**（本机窗口由 `fitWindowToScreen` 绑定在
  1440×900，脚本改不动窗口尺寸，需换显示器或加证据模式参数才能抓）；≥4 个任务时标签条滚动是否够用；
  高 DPI 1.25/1.5/2 与超宽窗口（>1600）未抓真实截图。
## 会话状态（2026-12-02，UI 精修第十四批：最后一个刻度外圆角归位；业主授权自行决定）

- 业主回复"都可以"（授权自定）。据此只执行风险最低、可量化的一项，其余四项（底栏 173、状态栏
  72 的预留行、微圆角整档减小、最小窗口尺寸）都会改动布局或交互保障，风险大于收益，**未做**。
- 实改：`ImageViewport` 的孤例 `radius: 9` → `Theme.radiusMedium`(10)——无第二实例可比，
  取最近的规范档位（`9ed0d4d` 之后另行提交）。半径不进布局，几何不变；image/probe 契约 37 项通过，
  QML 格式/lint 通过。
- 现状：**全仓 QML 已无刻度外的数字圆角**，仅剩刻意的 16（32 px 胶囊的一半）与 0。
- 累计实改 6 处，负面结论文档 6 条，均已入库；证据目录三套（起点/角标修正后/当前 HEAD）。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
- 仍需业主决策的四项见 `improvement-candidates.md` 7b-1 清单。
## 会话状态（2026-12-02，UI 精修第十三批：微圆角尺度入册（方案 A，逐像素不变））

- 业主未回复 A/B，按上批声明的默认执行**方案 A**（`36e2da2`）：
  - `VcsTheme.js` 新增微尺度令牌：`radiusHairline 1`、`radiusNano 2`、`radiusTag 3`、
    `radiusCardSmall 5`、`radiusOverlay 7`（`Theme.qml` 同步转发），并注明依据——**半径随元素
    自身高度走**（6 px 标记取 2–3、24 px 行取 5、舞台浮层取 7）；
  - **41 处**小圆角改用令牌；`VideoTaskTabs` 里唯一等于 `radiusSmall` 的字面量 `8` 也一并令牌化。
  - 现在全仓只剩 3 处数字圆角：`ChromeRestorePill` 的 16（= 32 px 胶囊的一半，刻意）、
    `ImageViewport` 的 9（孤例，暂留）、其余为 0（已无）。
- **零视觉变化**的论证：每个令牌都以被替换的那个数字声明（1/2/3/5/7），因此渲染结果逐像素相同，
  不需要重新审图——这也是选择方案 A 而非 B 的核心理由。
- 验证：QML 格式/lint 通过；qrc 门禁 76 文件/88 条目一致；UI 与契约套件 **232/233 通过**，唯一失败
  是既有已知的 Windows 剪贴板争用易感用例（隔离运行 1/1 通过）。
- 至此本阶段"统一控件尺寸/间距/字体/圆角"的**规范侧**工作完成：间距与字号早已令牌化，圆角现在
  补齐了微尺度。剩余工作属于"审美判断"（要不要把某类元素整体调大/调小），必须由业主定。
- 代码缺陷 backlog：**空**；全量 1692/1692（上一轮基线）、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第十二批：42 处小圆角分类——规律是比例微尺度，缺的是规范档位）

- 目标仍是 UI 设计精修。本轮把全部小圆角（≤7）逐处提取并分类，共 **41 处**（此前统计 42 处，含一处
  动态拼接后被去重）。分布：**r2 = 17、r3 = 16、r5 = 4、r7 = 2、r1 = 2**。

| 类别 | 示例（文件:元素） | 元素高度 | 现用半径 |
|---|---|---|---|
| 时间线标记 | `MetricTimelineLane:@peakMarker`、`@toggleHover`、`TimelineTracks:timelineMarker`、`TabbedInspector:timelineMarkerLegendSwatch-` | 6 / 10 / 11 | 2–3 |
| 徽标/小片 | `ComparisonViewport:@sourceBadge`(h15)、`NearbyFramesCard:@epochBadge`、`StatusBadge:@badgeContent`(h6)、`loopSeamTag`(h14) | 6–15 | 2–3 |
| 裁剪手柄 | `CropHandle` 四处 | 4 / 18 | 2 |
| 小卡片/行 | `DropConfirmationDialog:@droppedRow`(h24)、`SampleExportDialog:@cropRow`(h16)、`FadeBlendBand:imageFadeSlider` | 16–24 | 3–5 |
| 面板/浮层 | `ComparisonViewport:statusOverlay` | — | 7 |

- **关键发现**：这些值不是随手写的，而是**按元素高度的比例微尺度**——h≈4→r2、h≈6→r3、h≈15→r3、
  h≈24→r5、面板→r7。也就是说代码内部是**自洽**的；真正缺的是**规范里没有这一档**（`VcsTheme.js`
  的圆角刻度从 `radiusMicro = 4` 起步）。这才是"小圆角不在刻度上"的真正原因。
- 两个可选方案（**需要你判断，我不代签**）：
  - **A（零视觉变化）**：在 `VcsTheme.js` 里把微尺度补成令牌（如 `radiusNano 2`、
    `radiusTag 3`、`radiusSmallCard 5`），41 处改用令牌。外观逐像素不变，收益是杜绝未来再发明
    4/6/7 之类的值，并让"比例微尺度"成为显式规范。
  - **B（有视觉变化）**：把小元素统一提到 `radiusMicro = 4`。更"整齐"，但 6 px 高的标记会几乎变圆、
    4 px 高的裁剪手柄会像药丸——与 Resolve/FCP 的"小件近方"观感相反，我不建议。
- 我的建议：**A**。它符合目标里"优先复用和完善现有设计规范"的字面要求，且不承担审美风险。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第十一批：弹层内边距——基线并不存在，改判不改）

- 目标仍是 UI 设计精修。本轮原计划把 `ShortcutHelpOverlay` 的 `padding: 22` 统一到「对话框基线
  20」，核查后发现**这个基线并不存在**：四个对话框用的是 `leftMargin/rightMargin = 20`（内容外边距），
  而各弹层的**面板 padding** 本身是 12（ClipExportDialog 内层、ComparisonViewport）、0（ClipExport
  Dialog 外壳）、10/12（CompareModeBar 的胶囊）等各不相同——**padding 没有统一基线可对齐**。
- 因此**不改** `padding: 22`：为一处不存在的基线改 2 px，属于"为了完成任务而改"，违反本轮纪律。
  （同时更正上一批记录里"对话框基线 20"的表述——那说的是内容外边距，不是 padding。）
- 精修阶段累计：4 处实改（角标内缩 14→12、坐标卡圆角→令牌、菜单标签/快捷键间隙 10→8、检查器路径
  字号 fontMicro→fontCaption）；5 条负面结论（两个最大 chrome 块不可压、两档差异有据、重复实现非系统性、
  两侧排版词汇一致、padding 无统一基线）。
- 剩余可做：**42 处小圆角按元素类别分组定值**——这是唯一还没系统做过的轴向，需要逐件阅读（徽标/
  时间线标记/裁剪手柄/面板四类），收益中等、成本较高。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第十批：fontMicro 规则核对——两处越界已修）

- 目标仍是 UI 设计精修。`VcsTheme.js` 对 `fontMicro` 的规则是「仅装饰，不得承载关键动作或必读
  结论」。全仓 12 处使用逐处核对：多数是角标/元数据（NearbyFramesCard 的 kind/epoch/seam 标签、
  导出对话框与侧栏的小字）——属装饰，合规。
- **发现两处越界（`f39f63a`）**：图片检查器里的**两个源路径**（`imageInspectorPathA/B`）用
  `fontMicro`(10 px) 呈现。路径正是审查者确认「哪边是哪个文件」时必须读准的值，属必读结论；
  已提升为 `fontCaption`。两处都保持 `width: parent.width` + `Text.ElideMiddle`，因此变长只会
  更早省略、不会越界。
- 验证：QML 格式/lint 通过；Inspector/Image/Tabs 契约 **39 项通过**（含检查器适配类断言）。
- 累计已验证的精修（4 处）：角标内缩 14→12、坐标卡圆角字面量→令牌、菜单标签/快捷键间隙 10→8、
  检查器路径字号 fontMicro→fontCaption。
- 剩余可做：① 42 处小圆角按元素类别分组定值（需逐件阅读，收益递减）；② 弹层内边距统一
  （`ShortcutHelpOverlay` 22 vs 对话框 20）；③ 其余 10 处 fontMicro 已判定合规，除非新增元素。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第九批：跨工作区字号令牌对照——结论：词汇一致）

- 目标仍是 UI 设计精修。本轮查「视频 vs 图片同类读数的字号令牌是否同值」，统计各工作区文件里
  `Theme.font*` 的使用分布：

| 文件 | 令牌使用 |
|---|---|
| `ComparisonViewport`（视频画布） | fontCaption 18、fontSecondary 6、fontBody 2、fontCompact 2 |
| `ImageViewport`（图片画布） | fontCaption 9、fontSecondary 2 |
| `PlayerOsc`（视频底栏） | fontMono 2、fontSecondary 10、fontBody 1 |
| `ImageWorkspace` | fontCaption 38、fontSecondary 29、fontMicro 2、fontBody 3 |
| `NearbyFramesCard` | fontMicro 5、fontCaption 3、fontCompact 1 |

- 结论：**两侧画布共用同一套排版词汇**——`fontCaption` 承担紧凑标签、`fontSecondary` 承担值，
  一致性成立；`fontMono` 只出现在视频的时间码/帧计数，而 `VcsTheme.js` 的注释已明确它专用于
  "timecode, frame counters"，图片侧没有时间码因此不需要——差异有据。
- 至此本轮精修的四个候选轴里，①②（重复实现、跨工作区字号）都是**负面结论（无需改动）**，
  ①③④中已完成实改的是：角标内缩 14→12、坐标卡圆角 3→令牌、菜单标签/快捷键间隙 10→8。
- 仍可做（收益递减，需逐件阅读）：① 42 处小圆角按元素类别分组后定值；② 弹层内边距统一
  （`ShortcutHelpOverlay` 的 22 vs 对话框 20）；③ `fontMicro` 的 7 处使用是否都只是装饰
  （主题注释要求它不得承载关键动作或必读结论）。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第八批：菜单内边距核查 + 标签/快捷键间隙归位）

- 目标仍是 UI 设计精修。本轮查菜单类内边距：`VcsMenuItem` 行内边距 `leftPadding` 12（可选行
  30 的勾选槽）、`rightPadding` 12；`ApplicationMenuBar` 左右 12——**与全局 12 基线一致** ✓。
- 发现一处**刻度外**的间隙（`f8724c0`）：菜单行内「标签 ↔ 快捷键提示」的 `rightMargin: 10` 是
  全仓菜单里唯一不在间距刻度（4/8/12/16）上的值；已改为 `Theme.spaceMain`(8)，与其它
  label→value 间隙一致。QML 格式/lint 通过，menu/hover/tab 契约 **33 项通过**。
- 顺带记录的观察（未改）：`ShortcutHelpOverlay` 面板 `padding: 22`，而对话框基线是 20；差别 2 px，
  且是"帮助浮层"这类低频界面，暂不动——除非后续统一弹层内边距时一并处理。
- 累计已验证的精修：角标内缩 14→12（几何 y=12.0）、坐标卡圆角 3→令牌、菜单标签/快捷键间隙 10→8。
- 剩余可做：① 跨工作区读数类信息的**字号/行高令牌**是否同值；② 42 处小圆角按类别分组；
  ③ 弹层内边距统一（含上面那处 22）；④ 文档化的不变项不要重开。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第七批：重复实现排查——结论为止）

- 目标仍是 UI 设计精修。本轮按既定优先级查「同一视觉件的第二份实现」，方法是统计**在两个及以上
  文件里被定义**的 objectName。结果只有 4 个：`nearbyFramesCard`、`timelineThumbnailPopup`、
  `roiTripletStrip`、`videoTaskTabs`——**全部是「组件自己命名 + 实例同名」**，且已被
  `quality.objectname-shadowing` 门禁列为 accepted shadowing，不是重复实现。
- 结论：**重复实现不是本代码库的普遍问题**（真正的重复件是上一批查到的坐标卡，已统一口径）。
  这条负面结论值得记，避免后续会话反复扫。
- 目前已验证的 UI 精修成果（均有客观证据）：
  角标内缩 14→12（几何读到 y=12.0）、坐标卡圆角字面量 3→令牌；
  已核查不该动的：状态栏反抖动预留、底栏拇指间隙、两档纵向差异、浮层圆角两级制。
- 剩余可做（都需要比"扫一遍"更细的逐件阅读，收益递减）：
  ① 菜单的列表内边距（四个对话框已确认一致 20，菜单未查）；
  ② 同一读数类信息（帧号/时间码/缩放比/像素读数）在视频与图片两侧的**字号与行高令牌是否同值**；
  ③ 42 处小圆角按元素类别分组后定值（徽标/时间线标记/裁剪手柄/面板）。
- 纪律提醒：任何有视觉变化的改动必须用同一证据用例重跑并保留前后截图；不得用自动测试通过代替
  人工审美判断。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
## 会话状态（2026-12-02，UI 精修第六批：浮层圆角类别核查 + 重复实现口径统一）

- 目标仍是 UI 设计精修。本轮统计 `color: Theme.oscGlass` 这一类浮层共 **16 处**，圆角分布：
  `radiusSubtle`(6) 7 处（HUD/分析条/像素读数板/差异 peek/三个图片角标）、`radiusLarge`(12) 4 处
  （意图提示条/队列面板/打开进度/帧待定）、`radiusSmall`(8) 2 处、`radiusMicro`(4) 1 处、
  另有两处字面量。结论：**6 用于小型条状浮层、12 用于成块面板，是清晰的两级**，不是混用。
- 真问题只有一处（`7f5bfe1`）：**同一张「画布坐标读数卡」被实现了两次**——
  `OverlayCrosshair.qml` 用 `Theme.radiusMicro`，而 `ImageViewport.qml` 里的副本写死 `radius: 3`。
  已统一到令牌；QML 格式/lint 通过，crosshair/image 契约 **37 项通过**。
- 方法记录：这类"同一视觉件的第二份实现"比字面量本身更值得查——**先找重复实现，再谈令牌化**。
  两份实现各自演进时，圆角、内边距、边框都会分叉（本轮两处角标 14/12 也属同类）。
- 下一步候选：① 继续找**重复实现**（坐标卡、提示条、读数板这类小件在视频/图片两侧各有一份）；
  ② 弹层（对话框/菜单）的列表内边距是否同一基线；③ 同一读数类信息在两侧的字号/行高比对。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。
# 视觉审查问题台账

核对日期：2026-10-25；源码基线 `4ca3abb`（2.6.0 发布准备），清理前工作区干净。
本页只保留当前缺口、验收边界和已解决问题的定位索引。实现状态经源码核对；
没有在本次文档整理中重新运行产品测试、GUI 或硬件门禁。

**待修复**表示有明确缺口；**待验证**表示实现已有但证据不足；**待复核**表示旧报告的
发现尚不能直接定性当前版本；**待决策**不构成实现授权。产品取舍见
[决策登记册](decision-register.md)，代码/测试路由见 [Agent 指南](../agent-guide.md)。

## 会话状态（2026-12-02，UI 精修第五批：画面角标对齐到共享角内缩，附前后证据）

- 目标仍是 UI 设计精修。横向基线统计（`leftMargin/rightMargin/margins` 取值直方图）显示内侧基线是
  **12（28 处）**，而**只有 2 处用 14**，且都在 `ImageWorkspace.qml`——正是画面上的两个浮动角标
  （就地 A/B 切换徽标、peek 徽标）。视频侧同类浮层（像素读数板）落在 12，主题刻度也是
  `spaceGroup = 12`。这与状态行注释里记过的"旧的 14 比上面每行深 2 px"是同一类问题。
- 修复（`191931a`）：两处 `margins: 14` → `Theme.spaceGroup`；宽度钳制的字面量 `- 28`（= 2×14）
  同步改为 `- 2 * Theme.spaceGroup`，让内缩与钳制不会再次各自漂移。
- **可量化证据**（不是断言）：几何证据用例新增记录这两个角标，改后捕获读到
  `imageInPlaceBadge.y=12.0`、`imagePeekBadge.y=12.0`（改前源码是 14）。
- 前后截图（同用例、同环境、DPR 1.5）：
  - 改前 `out/verification/ui-baseline-20261202/`（12 张）
  - 改后 `out/verification/ui-after-20261202/`（12 张，含这两个角标的几何行）
- 验证范围：QML 格式/lint 通过；`format-check-changed` 1/1 干净；受影响的
  `ui.MainQmlContractTests.(Image|StageOverlay|ChromeGeometry)` **39 项通过**；证据用例通过。
- 过程记录（值得记的教训）：这轮我用 PowerShell 字符串替换改 C++ 时把 `` `n `` 写成了字面量、
  又把 `recordStageArea` 的参数列表删坏了——**先用行级重建、再跑 `format-check-changed` 才收敛**。
  改测试代码时优先用编辑工具或行级重建，不要用带转义的多行字符串替换。
- 下一步候选：① 同类检查**弹出的浮层**（对话框/弹出菜单的角内缩与列表内边距是否同一基线）；
  ② 视频侧浮层与图片侧浮层的**圆角类别**（`oscGlass` 类浮层是否统一 6/8）；③ 同一读数类信息在两侧
  的字号/行高比对。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。

## 会话状态（2026-12-02，UI 精修第四批：两档几何比对——差异均有档位理由）

- 按上一批承诺，用已入库的 `chrome-geometry.txt` 做 1440×900 与 960×640 两档**逐项比对**（同
  objectName、同字段），只看真正变化的项：

| 元素 | 1440 → 960 | 判定 |
|---|---|---|
| `activeSourceStrip` w | 1440 → 259 | 紧凑档与模式栏**并排合并成一行**（文档记录的分档行为）✓ |
| `compareModeBar` w | 1440 → 689 | 同上，并排占用余宽 ✓ |
| `transport` h | **173 → 139** | 紧凑档收起第一层与内边距（注释写明紧凑档隐藏 metrics lane、读数并入区间行）✓ |
| `mediaViewportFocusTarget` h/w | 603×1412 → 417×932 | 跟随窗口 ✓ |
| `imageCommandPanel` h | **113 → 72** | 图片紧凑档把命令面板压成单行带 ✓ |
| `imageStatusBar` h | **72 → 40** | 紧凑档把读数表抬进按需面板、只留提示带 ✓ |
| `stage` h/w | 661×1388 → 474×908 | 跟随窗口 ✓ |
| `window` | 1440×900 → 960×640 | 基准 ✓ |

- 结论：**纵向没有发现"无理由"的两档差异**——每一处高度变化都能对上代码里已有的分档分支。这
  说明此前多轮 UI 修正把纵向节奏做扎实了；继续在纵向找"没理由的差异"是低产出方向。
- 横向还没系统比对过（本轮只比了纵向）：下一步该量化
  - 各区域左右内边距的**基线**（外层 14 + 内层 12？视频与图片两侧是否一致）；
  - 同一类信息（帧号/时间码/缩放比/像素读数）在视频与图片两侧的**字号、行高、字重**是否同值；
  - 是否存在同一视觉类别用不同圆角/间距（上一批的 42 处小圆角按类别分组）。
- 工具与证据不变：`DVS_REVIEW_EVIDENCE_DIR=<dir> ctest --preset dev -R ChromeGeometryAndScreenshotEvidence`
  可随时重跑；基线截图与几何在 `out/verification/ui-baseline-20261202/`。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。

## 会话状态（2026-12-02，UI 精修第三批：两个"最贵" chrome 块都有文档理由，改向别处）

- 目标仍是 UI 设计精修。本轮先去核实上一批量出的两个最大机会，结论是**都不能按"瘦身"处理**：
  1. **图片状态栏 72 px**（`ImageWorkspace.qml:5358`）：高度是
     `statusHints.height + max(Theme.hitAreaMinimum, statusDetails.implicitHeight) + Theme.spaceMain`。
     源码注释写明这是**反抖动设计**——"悬停时先预留一行读数，否则读数出现会把画面顶动、坐标随之改变"，
     并明确说"把数字压进更短的一行正是本布局已经移除的做法"。硬压它等于回退一个已解决的问题。
  2. **视频底栏 173 px**（`PlayerOsc.qml:307`）：高度是
     `max(0, tracks.y) + tracks.height + 13 + transport.implicitHeight + Theme.spaceMain`，其中
     **13 px 是拇指安全间隙**（注释：protect the thumb），尾部 `spaceMain` 是与时间线一致的间距。
     同样是刻意构图，不是留白浪费。
- 结论：**chrome 占高比 28%/23% 是当前设计的重心选择**，不是缺陷；继续按"把数字压低"的思路做，会
  破坏已有交互保障。下一阶段的精修应转向目标里其余可客观检验的条目：
  - **对齐基线与左右内边距一致性**（如状态行注释里记录的 12 vs 14 差异——同类问题可能还有）；
  - **面板/卡片边框与背景重复**（"减少不必要的边框、嵌套卡片、背景框"）；
  - **圆角/间距口径**（上一批的 42 处小圆角、83 处间距字面量，需先按元素类别分组再定值）；
  - **跨工作区一致性**（同一类信息在视频/图片两侧的字号、行高、内边距是否同值）；
  - **缩放档位间的跳变**（1440 与 960 两档几何已入库，可逐项比对"同一元素在两档的差异是否都有理由"）。
- 已备好的证据与工具：`out/verification/ui-baseline-20261202/`（12 张截图 + 146 行几何）；
  重跑方法 `DVS_REVIEW_EVIDENCE_DIR=<dir> ctest --preset dev -R ChromeGeometryAndScreenshotEvidence`。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。

## 会话状态（2026-12-02，UI 精修第二批：基线几何与截图证据已建立）

- 目标仍是 UI 设计精修。本轮**不猜布局，先建仪器**：复用既有
  `ui.MainQmlContractTests.ChromeGeometryAndScreenshotEvidence`（该用例本来就记录逐区域几何并在
  `DVS_REVIEW_EVIDENCE_DIR` 下写截图），设 `DVS_REVIEW_EVIDENCE_DIR=out/verification/ui-baseline-20261202`
  运行，得到**基线证据**：12 张统一条件截图（video-default/range/roi-triplet/min、image-default/edit/
  details/diff/fade/side-by-side/wipe/min 1440 与 960）+ `chrome-geometry.txt`（146 行，DPR=1.5，
  屏幕 S2719DGF 1899×832）。
- **实测的 chrome 预算（logical px）**：

| 场景 | 窗口 | chrome 构成 | chrome 占高 | 画布 |
|---|---|---|---|---|
| 视频 1440 | 1440×900 | 模式栏 40 + 源条 40 + 底栏 **173** | **253 / 900 = 28.1%** | 1412×603 |
| 视频 960（最小） | 960×640 | 合并单行 40 + 底栏 **139** | **179 / 640 = 28.0%** | 932×417 |
| 图片 1440 | 1440×900 | 命令面板 113 + 状态栏 **72** + 上下留白 24 | **209 / 900 = 23.2%** | 1388×661（面积 917,468） |
| 图片 编辑 1440 | 1440×900 | 命令面板 105 + 状态栏 72 + 24 | 22.3% | 1388×669 |
| 图片 960 | 960×640 | 面板 72 + 状态栏 **40** + 24 | 21.3% | 908×474（面积 430,392） |

- 由此得到两个**可量化**的最大机会（都还没改，需要视觉决策）：
  1. **视频底栏 173 px**（占窗口 19.2%）：其中播放层 40 + 区间行 32，其余约 101 px 是第二组行与
     内外边距——是当前最贵的单块 chrome。最小窗口时同一底栏只有 139 px（差 34）。
  2. **图片状态栏在 1440 是 72 px、在 960 是 40 px**：同一块信息在两种尺寸下占高相差 80%，说明
     1440 档里有多行信息或额外留白；把它收到 40–48 可直接把画布高度提高 24–32 px（≈ +3.5%）。
- 以上都是"改前"的数字。任何改动后我会用**同一用例、同一环境**再跑一次，产出"改后"截图与数字，
  并把两套对比交给你人工审查；我不会代替你判断美观。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过。

## 会话状态（2026-12-02，UI 精修第一批：设计令牌与实际用量的差距审计）

- 目标已切换为**系统性 UI 设计精修**。本轮按目标要求先做**全局审计**（不孤立改单个组件），下面是
  可复现的量化结果，作为后续每一步的依据。
- 设计令牌来源：`src/ui_qml/qml/Theme.qml` → `VcsTheme.js`（单一来源）。
  - 间距刻度：`spaceNone 0`、`spaceMicro 4`、`spaceMain 8`、`spaceGroup 12`、`spaceSection 16`；
  - 圆角刻度：`radiusMicro 4`、`radiusSubtle 6`、`radiusSmall 8`、`radiusMedium 10`、`radiusLarge 12`、
    `radiusCard 18`、`radiusPill 999`；
  - 字号：10/12/14 等十余档；行高、控件高度（`barRowHeight 40`、`playButtonHeight 40/44`、
    `controlStripMinHeight 64/MaxHeight 80`）均在令牌内。
- **实际用量 vs 刻度**（扫 `src/ui_qml/qml/*.qml` 的字面量，排除经 `Theme.*` 的引用）：

| 类别 | 字面量处数 | 刻度外的值（次数） |
|---|---|---|
| `font.pixelSize` | **0** | 无——字号已完全令牌化 |
| `spacing` | 83 | **6（23）**、**10（12）**、2（11）、7（5）、14（3） |
| `radius` | 47 | **3（17）**、**2（17）**、5（4）、1（3）、7（2） |
| `margins`/四边 margin | 24 | 10（9）、2（3） |

- 字面量最多的文件（后续优先处理）：`ImageWorkspace.qml 21`、`TabbedInspector.qml 14`、
  `ImageEditDialogs.qml 11`、`NearbyFramesCard.qml 11`、`ComparisonViewport.qml 11`、
  `SampleExportDialog.qml 11`、`ImageViewport.qml 10`。
- 圆角小值的分布（42 处，id 取自最近的 `id:`）：`sourceBadge`/`epochBadge`/`toggleHover`/
  `peakMarker` 为 3，`coordCardRow`/`loopSeamTagRect` 为 2，`CropHandle` 四处为 2，`statusOverlay`/`FadeBlendBand` 为 7，`DropConfirmationDialog`/`ImageEditDialogs`/`ImageWorkspace` 为 5。
  **这些不是同一类元素**（徽标、时间线标记、裁剪手柄、面板），不能统一成一个值——手柄需要"接近方
  形"、徽标需要"略圆"，属于不同的视觉类别。因此**先定类别再定值**，不做全局替换。
- 结论与下一步（未执行，需证据）：
  1. 间距 6 用了 23 次（比 `spaceGroup` 还多），说明产品的真实节奏里缺一档"紧"；下一步要么在规范里
     补 `spaceTight 6` 并让这 23 处改用令牌（零视觉变化），要么把它归并到 4/8（有视觉变化，需前后
     截图）。**先量化 chrome 预算**再决定，避免为一致而一致；
  2. 主要工作区的 **chrome 占高比与画布利用率**必须实测（视频/图片、正常与最小窗口），这是目标里
     "突出画面本身"的客观指标，也是挑"哪一条栏最该瘦身"的依据；
  3. 任何有视觉变化的改动都要按目标要求生成**统一条件下的前后截图**留给你人工审查，我不能代替你
     判断美观。
- 环境说明：截图与运行时几何需要一次可见运行（渲染前后各一次），届时我会明确说明这是可见运行。
- 代码缺陷 backlog：**空**；全量 1692/1692、完整 clang-tidy、QML/qrc/脚本门禁通过；远端 `main`
  已同步 `a7902ee`。

## 会话状态（2026-12-01，第九十二批，历史）

- 基线：本轮起点 `e285cd4`，当前 `93bb000`。本轮只补运维文档（`93bb000`）：把「素材质量决定门禁
  含义」写进 `real-environment-verification.md`（CRF↔码率阶梯、验收用 3–8 Mbps 即 `-Crf 26` 附近、
  `-Crf 20` 只是压力上限、比较不同运行前先核对清单 `crf` 字段），避免下次又拿压力上限素材判验收。
- **当前阻塞（连续多轮）**：能继续推进的三件事都需要你，且都不在我能单方面执行的范围：
  1. **第二次可见运行**：用 `out/verification/perf-fixtures-realistic`（`-Crf 26`，4.61 Mbps，帧数/
     全解码/契约哈希均已独立验证）复跑 `1080p60-2source`，才能定性 0.72% 丢弃率是夹具压力还是产品
     问题；
  2. **门禁策略**：现行 `!allHardware → passed=false` 且 `failure` 为空，软件解码运行永远无法通过；
     要决定放宽断言还是单开软件门槛；
  3. **启动延迟**（warm ≈ 1.74 s，需 profiler + 可见运行）与**功能决策**（J/K/L 快捷键、菜单接线抽离）。
- 已无不需要外部条件的实证缺口可做：缺陷 backlog 空；全量 1688/1688；完整 clang-tidy 通过；QML/
  qrc/脚本/硬编码路径门禁通过；可访问性审计已收敛并固化成表格（第八十九批）。
- 建议下一步（等你）：先给第二次可见运行，跑完我就能给出「丢弃率是否超限」的确定结论；或直接定
  门禁策略，我照此改断言与报告文案。

## 会话状态（2026-12-01，第九十一批，历史）

- 基线：本轮起点 `7a5e841`，当前 `f34cfeb`。本轮**不消耗**可见运行授权，只做下一步的准备。
- 上一批的门禁失败暴露了夹具码率问题（`a` 11.1 Mbps、丢弃率 0.72% 超 0.5% 门槛）。本轮先量化
  「码率 ↔ CRF」（1080p60 合成源，20 s 样本）：**CRF 20 = 11.13 Mbps，23 = 7.57，26 = 4.63，
  30 = 2.92**。真实审查素材（游戏/算法输出）通常 3–8 Mbps，因此 CRF 20 是压力上限，不是典型值。
- 生成器加入 `-Crf`（`f34cfeb`，默认 20 保持既有含义，清单记录本次用的质量），并生成了一套
  **现实码率**素材到 `out/verification/perf-fixtures-realistic`（`-DurationSeconds 300 -Crf 26`，
  即 305 s 含余量）：8 个文件、**24 项自检通过**。
- 独立验证（不依赖生成器自身结论）：
  - 帧数精确：1080p60 各 **18300**、1080p120 各 **36600**（= 305 s × 帧率，确认余量确实存在）；
  - 码率：`gate-1080p60-a` **4.61 Mbps**（上一套 11.1），`gate-1080p120-a` 6.15 Mbps；
  - **全解码 0 错误**（8 个文件逐个 `ffmpeg -f null -`，上一批的 `Packet corrupt` 告警确实与素材
    无关）；
  - diff 契约里的 source 哈希与实际文件一致。
- 现状：同一 profile（`1080p60-2source`）用这套素材复跑，才可能把「丢弃率是否真的超限」从
  「夹具压力过大」里分离出来。**需要第二次可见运行授权**（约 5–6 分钟）。
- 代码缺陷 backlog：**空**。
- 需要你决策：① 用现实码率素材复跑 `1080p60-2source`（推荐，能定性丢弃率问题）；② 门禁是否纳入
  软件解码路径；③ 启动延迟剖析、J/K/L 快捷键、菜单接线抽离维持原状。

## 会话状态（2026-12-01，第九十批，历史）

- 基线：本轮起点 `feeaeae`，当前 `8b4235b`。**业主已授权一次可见运行，本轮跑了正式门禁 profile
  `1080p60-2source`（Release、300 s、可见窗口约 5 分钟）。结果：失败，但失败本身给出了两条硬证据。**
- **运行结果（`out/performance/results/`）**：
  - `failure="playback-ended-before-duration"`，`passed=false`，退出码 1。
  - 但解码是**硬件**的：`all_d3d11va=true`，两个源 `backend=d3d11va`、`fallback_reason=""`、
    `device_generation=1`，解码 383 µs 均值（p95 826/766 µs），零 `device_loss_reports`，
    `zero_copy_sets=17871`，`speed_ratio=1.0000`，`frame_sets_skipped=129`、
    `late_frame_sets=178`、`shutdown_completed=true`（105 ms）。
  - `steady_media_us=299,983,334` vs 300 s → **恰好差 1 帧（16.7 ms）**。
  - 显示：`screen_refresh_hz=144`、`display_interval p50 17 ms`；`open_first_frame_ms=259`。
- 结论 1（工具缺陷，已修 `8b4235b`）：harness 的判定是 `playbackTimer.elapsed() < duration` 即
  `playback-ended-before-duration`，而我的生成器把素材做成**恰好等于门禁时长**，最后一帧落在计时器
  之前 → 一帧竞态。生成器现在多生成 `-MarginSeconds`（默认 5 s）尾部并同步核对帧数；文档写明
  「素材时长必须大于门禁时长」。冒烟验证：`-DurationSeconds 3 -MarginSeconds 2` → 5.000 s / 300 帧 /
  22 项自检。
- 结论 2（**未解决的真实测量**）：即使越过边界，本次丢弃率 **0.72%（129/17871）** 仍超过 AGENTS 的
  0.5% 门槛。素材 `a` 是 10.6 Mbps 的高熵合成画面（397 MB/300 s），`b` 只有 0.3 Mbps；**不能**据此
  断言产品在真实素材上会超限，也不能断言不会。要判定需要：把素材换成更接近真实审查素材的码率
  （或确认这就是压力上限），再跑一次；这需要第二次可见运行授权。
- 另一个发现（值得记）：播放过程中 FFmpeg stderr 出现 `Packet corrupt` / `Invalid NAL unit size`，
  但对两个素材做**全解码**检查是 **0 条错误**——说明这些告警来自 harness 运行期的读取/seek 路径，
  不是素材损坏。诊断时先全解码排除素材，别被 stderr 误导。
- 代码缺陷 backlog：**空**（两条待办均为「工具参数/夹具内容」与一次未完成的测量）。
- 需要你决策：① 是否再给一次可见运行，并把素材改成更接近真实码率的版本（我可以先在
  `out/verification` 生成并验证，不动 `out/performance` 的现有集合）；② 门禁是否纳入软件解码路径；
  ③ 启动延迟剖析、J/K/L 快捷键、菜单接线抽离三项维持原状。

## 会话状态（2026-12-01，第八十九批，历史）

- 基线：本轮起点 `adc5d5c`，本轮为复核轮（无产品代码改动预期，结论如下）。
- 可访问性线**收敛**：逐个复核后，只有两处真缺口（这两批已修），其余要么已带锚点，要么**从基类
  语义继承**。以下是可以直接用的结论，不要再重复审计：

| 控件/组件 | 状态 |
|---|---|
| `VcsToolButton`（走带/工具栏按钮） | 有 `Accessible.name`（取自 helpText 或 text）+ description |
| `ReviewActionButton`（审查动作按钮，含 ROI 缩放步进） | 继承 `Button`：角色 Button、名字取 `text`、可 Tab 聚焦、可被辅助技术按下；自己补了 description |
| `VcsMenuItem` / 菜单项 | 继承自 Action/`MenuItem`，名字取 text |
| `ActiveSourceStrip`（视频源条） | 6 处 `Accessible.name`（全画布直看/时间线主源/参考源/管理源/关闭视频等） |
| `NearbyFramesCard` / `WipeHandle` / `FadeBlendBand` / `InspectorTabButton` | 均有 role+name（StaticText 或按钮语义） |
| `ImageSourceChip` | 本会话修好（`858f761`）：侧别+文件名+空槽措辞+直看按下动作 |
| `ChromeRestorePill` | 本会话修好（`0b503fb`）：按钮语义+口播与可见文案同源 |
| `IssueLogPanel` | 面板内按钮全部是 `VcsToolButton`（有名字），行内容是 `Text`（Qt 默认作为 StaticText 播报）；面板自身的可用性问题由既有 `tst_issue_log_panel.qml` 覆盖（关闭按钮在面板内、状态/错误换行时命令仍在、命令行钉底、行点击只恢复一次、命令绑到各自信号）——正是目标 D 节点名的那几条 |
| `RoiTripletStrip` | **绘制面**（D3D11 直接采样三个局部窗口），唯一控件是 `ReviewActionButton`，故无需自身可访问元数据 |
| `ImageTaskTabs` | 溢出与键盘选择已有用例（`test_keyboardSelectionAndOverflow`） |

- 结论：**可访问性方向暂无可继续的实证缺口**；若将来新增"自绘 + 只能看"的交互控件，照
  D-046/本轮表格的做法补 role+name+pressAction 并加一条锚点。
- 代码缺陷 backlog：**空**。
- 需要你决策（连续第五轮）：正式门禁 profile 复跑、门禁是否纳入软件解码路径、启动延迟剖析、
  J/K/L 新增快捷键、菜单与快捷键接线抽离。**这五项之外，我已找不到不需要外部条件的实证缺口**。

## 会话状态（2026-12-01，第八十八批，历史）

- 基线：本轮起点 `8f7e2ae`，当前 `858f761`。
- 继续可访问性线，按上一批确认的做法逐个读自绘控件：**`ImageSourceChip`（图片侧源芯片，视频源条
  的对应物）零可访问元数据**（对照：`ActiveSourceStrip` 有 6 处 `Accessible.name`）。读屏器在图片
  工作区里拿到的是**无名卡片**：不知道它是 A 还是 B、显示的是哪个文件、激活会把画布切到该源。
- 修复（`858f761`）：`Accessible.Button` + 名字由「侧别字母 · 标题」组成（空槽时明确念「未载入」，
  避免念一个空标签）+ 完整路径作为 description + `onPressAction` 上报与点击相同的直看请求。
- 防回归：锚点门禁加到 **21 declared, 21 matched**；新增 `ui.ImageSourceChip.scale-{1,1_25,1_5,2}`
  组件契约，覆盖侧别与文件名、空槽措辞、description，以及「标题晚到也要同步进播报」。
  **变异证据**：删掉 `Accessible.name` → 三条用例失败（名字为空）。
- 验证：QML 格式/lint 通过；芯片拖放契约 + 图片打开/编辑契约 **14 项通过**；门禁 21/21。
- 过程记录：第一次用 PowerShell 字符串替换加锚点**没匹配上**（门禁仍报 20），改用精确编辑工具后
  才真正加上——这种「以为自己改了、其实没改」的情况必须回读校验（本轮已按此复查）。
- 代码缺陷 backlog：**空**。
- 需要你决策（连续第四轮）：正式门禁 profile 复跑、门禁是否纳入软件解码路径、启动延迟剖析、
  J/K/L 新增快捷键、菜单与快捷键接线抽离。
- 下一步候选：① 同法复核 `RoiTripletStrip`（ROI 三联窗口）、`WipeHandle`/擦除手柄、`ReviewContextMenu`
  等自绘交互控件；② 等你的决策项。

## 会话状态（2026-12-01，第八十七批，历史）

- 基线：本轮起点 `24b9f8b`，当前 `0b503fb`。
- 本轮修的是我自己三批前写下的真实缺口（P1 可达性，`0b503fb`）：**演示模式的恢复药丸是交互控件却
  没有任何可访问元数据**——读屏器既不知道它存在，也不知道激活它会恢复界面。它现在是
  `Accessible.Button`：名字与可见标签共用同一个 `labelText` 属性（口播与画面文案不会各改各的），
  外加一句说明"恢复菜单、工具栏与检查器"，以及 `Accessible.onPressAction` 上报与点击相同的恢复
  请求。
- 防回归两道：`quality.accessibility-anchors` 增加锚点（**20 declared, 20 matched**），删掉绑定会
  红；组件契约新增用例读取 role/name/description 并比对"口播文案 == 可见文案"。**变异证据**：删掉
  `Accessible.name` → 用例失败并报 `the capsule announces nothing`。
- 验证：QML 格式/lint 通过；药丸 DPI 契约 4/4；chrome 切换与沉浸模式契约；锚点门禁；本节测范围
  共 **11 项通过**。
- **方法记录（否证）**：先试过用静态脚本扫「有 TapHandler/MouseArea 但父级无 Accessible」——41 个
  候选里绝大多数是控件内部的 MouseArea（父控件已带 Accessible），噪声太大**不可用**。可靠做法是
  逐个组件读代码确认"这个自绘控件是不是可交互、是否只说给眼睛看"。
- 代码缺陷 backlog：**空**。
- 需要你决策（连续第三轮）：正式门禁 profile 复跑、门禁是否纳入软件解码路径、启动延迟剖析、
  J/K/L 新增快捷键、菜单与快捷键接线抽离。
- 下一步候选：① 用本轮确认的做法，逐个复核其余**自绘可交互控件**的可访问性（源码条、配对行、
  ROI 三联窗口、擦除手柄等——有些已有 `Accessible`，有些可能只有视觉反馈）；② 等你的决策项。

## 会话状态（2026-12-01，第八十六批，历史）

- 基线：本轮起点 `2c880e4`，当前 `e126e1a`。
- 本轮把本会话确立的一条**产品规则**写进决策登记册（`e126e1a`）：**D-046 · 保存类动作不得把审查
  素材当作写入目标**。四处实现与各自的"能失败"证据都写进条目：编辑副本（本侧源 + 声明对侧）、
  对比图另存（当前源）、片段导出（比较任一源）、问题记录另存（媒体扩展名，不依赖会话状态）。
  规则一句话：**保护点在控制器的事务写入之前，不是对话框的默认文件名**；新增可选目标的写入动作
  必须补一条"守卫失效就变红"的用例。同时修正 D-013 的实现列——它此前只写「视频列表与图片游标」，
  漏了图片配对模型（第七十二批补上）。
- 自查：D-046 里点名的四处符号逐个 grep 确认存在（`setProtectedSourcePaths`、
  `comparisonSaveTargetIsReviewedSource`、`targetsAComparedSource`、`saveIssues` 的媒体守卫），
  条目里没有残留的引号残留（`'''` 计数 0）。
- 另一项廉价证据：重建后的 CLI 冒烟 `CompareStationCli --startup-check` **退出 0、27 ms**。读实现
  确认它**成功后不打印**（只在模块名不匹配时打印 `DVS_STARTUP_MODULE_CHECK_FAILED`），所以"没有
  输出"是设计而非缺陷——记下来，避免后来者把这个当 bug 改。
- 当前树的验证状态不变：全量 1688/1688、完整 clang-tidy 通过、QML 与 qrc 门禁通过、脚本与硬编码
  路径门禁通过；PERF-01 软件解码已实测，门禁素材已置备并独立验证。
- 代码缺陷 backlog：**空**。
- **剩余候选全部需要你决策或一次可见运行**（连续第二轮如此，按纪律继续记录并等待指示）：
  正式门禁 profile 复跑、门禁是否纳入软件解码路径、启动延迟剖析、J/K/L 新增快捷键、菜单与快捷键
  接线抽离。
- 下一步：等你指示；在此之前只做不改变产品行为、可独立验证的维护性工作。

## 会话状态（2026-12-01，第八十五批，历史）

- 基线：本轮起点 `0941add`，当前未改动产品代码（纯验证轮）。
- 补上本会话欠下的一项验证：**完整 `clang-tidy`（`-Target lint`）**。理由是我这几轮改过**公共接口**
  （`ImageFolderPairModel::rowForFileNames`、`ImageEditController::setProtectedSourcePaths`、
  `ClipExportController::targetsAComparedSource`、`IssueLogController` 的目标守卫），而仓库规则只
  允许对「不涉公共契约」的低风险改动推迟完整 lint。
  结果：**122 个编译单元、退出 0、无用户代码告警**（末条 TU 的统计里 40524 条噪声全在非用户代码，
  1 条 NOLINT 是既有抑制）。
- 方法记录：`-Target lint-changed` 只看**工作树**改动（`git diff` + 未跟踪文件），本轮所有改动都已
  提交，所以选择为空——已提交的改动要用完整 `lint` 或手动指定文件；不要因为 `lint-changed` 通过就
  认为已提交的公共契约改动被 lint 过。
- 当前树的验证状态（截至本轮）：
  - 全量软件套件 **1688/1688 通过**（第八十四批，1107.72 s）；
  - 完整 `lint` 通过（本轮）；`dvs_format_check_qml` / `dvs_lint_qml` 通过；qrc 门禁
    76 个 QML/JS 文件与 88 条条目一致；`check-script-integrity`（51 个脚本）与
    `check-hardcoded-paths`（112 个可执行文件）通过；
  - PERF-01 软件解码端到端已实测（第七十九批），门禁素材已置备并独立验证（第八十三批）。
- 代码缺陷 backlog：**空**。
- **剩余候选全部卡在需要你决策或一次可见运行**（与 `improvement-candidates.md` 第 8、9 条一致）：
  1. 正式门禁 profile 复跑（`1080p60-2source` 等，约 5 分钟可见窗口）——素材与哈希已就绪；
  2. 门禁是否纳入软件解码路径（现行 `!allHardware → 失败`，软件运行永远 `passed=false`）；
  3. 启动延迟剖析（warm ≈ 1.74 s，已排除检查器/注册/GPU 后端，下一步需要 profiler 与可见运行）；
  4. J/K/L 穿梭键（新增快捷键，需业主点头）；
  5. 菜单与快捷键接线的进一步抽离（`Main.qml` 6890 行，高风险独立线程，收益需先量化）。
- 下一步：等你对上面任何一项给出指示；在拿到指示前，继续做无外部条件的验证性工作。

## 会话状态（2026-12-01，第八十四批，历史）

- 基线：本轮起点 `10d445a`，当前 `e034955`；最终树全量 **1688/1688 通过、退出 0、1107.72 s**。
- 本轮是一次「抽离之后的全量验收」，暴露了三件事，全都修好了：
  1. **两个文件锚定的质量门禁被抽离打破**（`a65cf4e`）：`quality.objectname-shadowing` 抓到我在
     `NotificationStack.qml` 里给 `OpenFailureNotice` 实例又设了一次 objectName（组件自己已经叫
     `openFailureNotice`，实例再设就是遮蔽）；`quality.accessibility-anchors` 要求「意图通道会被
     读屏器念出」的锚点在 `Main.qml`，而那句 `Accessible.name` 已随代码搬进通知组件——锚点跟着
     代码走（同一锚点、同一覆盖计数，换文件）。教训：**按文件锚定的门禁在抽离后必须跑全量**，
     局部套件看不到它们。
  2. **`ui.video_file_sidebar.Windows` 的失败是我自己造成的**：全量还在跑时我又并发起了
     `ctest -R`，两个 ctest 抢同一批测试资源；隔离运行 2/2 通过。教训：全量运行时不要再并行发起
     任何 ctest。
  3. **新加的药丸用例 `ui.ChromeRestorePill.scale-2` 偶发**（`6c5b24f`）：`waitForRendering` 之后
     仍可能停在「标签宽度尚未落位」的那一帧，点击打在过期的零宽盒子上。改成先等胶囊有真实几何再
     瞄准、并放宽点击后的等待；**连跑 3 次 4/4 通过**，随后全量干净。
- 文档一致性（`e034955`）：`improvement-candidates.md` 的开篇结论与 `Main.qml` 现状都过期了（还
  写着 7052 行、还没抽三块被动浮层），且启动分析有一段重复的半截；现已按当前事实重写，并把两条
  需要业主决策的事项单列（正式门禁 profile 复跑、门禁是否纳入软件解码路径）。
- 代码缺陷 backlog：**空**。
- 需要你决策：① 是否跑一次正式门禁 profile（约 5 分钟可见窗口，素材已就备）；② 门禁是否纳入
  软件解码路径（`!allHardware` 断言）。
- 下一步候选：① 上述两条决策落地；② 启动延迟剖析（需可见运行/profiler）；③ 菜单与快捷键接线
  的进一步抽离（`Main.qml` 6890 行，属高风险独立线程）。

## 会话状态（2026-12-01，第八十三批，历史）

- 基线：本轮起点 `3a09291`，当前 `249da0d`。
- 上一批如实记下的缺口（「300 秒默认时长没实际跑过」）本轮**已关闭**：用
  `generate-performance-fixtures.ps1 -DurationSeconds 300` 在后台置备了正式素材（`out/performance`，
  纯 CPU、无窗口），**24 项自检通过**，八个文件一次备齐（60/120 的 a/b/c、rot90、diff 配对）。
- **独立验证**（不依赖生成器自身的结论）：
  - 用产品自己的媒体探测 `CompareStationCli --probe` 逐个检查：全部 `exit 0`、`rate` 正确、
    帧数精确（1080p60 各 **18000** 帧、1080p120 各 **36000** 帧，即 300 s × 帧率）。
  - 核对 diff 契约里的两个哈希与实际文件：`sourceFileSha256` 与 `fixtureFileSha256` **均匹配**
    ——这正是门禁启动前会做的断言。
  - 体积：八个素材合计 **1.7 GB**（`testsrc2`/`testsrc` 在 CRF 20 下码率偏高；`smptebars` 只有
    1.6 MB）。`out/` 已忽略，runner 用 `DVS_PERFORMANCE_FIXTURE_ROOT` 指向自己的目录。
- 文档一致性（`249da0d`）：`docs/self-hosted-runner.md` 原来仍写「手工置备九个素材 + 之后单独跑
  diff 生成器」，现改为一条命令置备（保留单独重建配对的命令），并说明清单哈希描述本机 FFmpeg
  构建。
- 仍未做的（需要你同意的一次可见运行）：用这批正式素材跑一次 `run-performance-gate.ps1` 的某个
  profile（例如 `1080p60-2source`），核对 `DVS_BENCHMARK_SUMMARY` 与硬件门禁结论。
- 代码缺陷 backlog：**空**。
- 需要你决策：① 是否跑一次正式门禁 profile（约 5 分钟可见窗口 + 结果核对）；② 门禁是否纳入
  软件解码路径（`!allHardware` 断言）。
- 下一步候选：① 上述门禁 profile 复跑；② 启动延迟（同样需要可见运行）；③ 图形/解码侧「慢设备」
  回退路径（需先有证据）。

## 会话状态（2026-12-01，第八十二批，历史）

- 基线：本轮起点 `f3ad940`，当前 `a0ea860`。
- 本轮补的是**运维缺口**（P4）：门禁素材此前写着「无入库生成器，按清单手工置备」——换一台机器
  或 CI 上根本跑不了门禁。新增 `tools/testing/generate-performance-fixtures.ps1`（`a0ea860`）：
  - 生成 1080p60 与 1080p120 的 a/b/c（内容分别为 `testsrc2` / `testsrc` / `smptebars`，便于比较
    模式看出差异），固定 x264 参数；
  - 旋转素材用 `-display_rotation 90` **只改显示矩阵、不动编码像素**（先验证过
    `-metadata:s:v rotate=90` 在本机 FFmpeg 上根本不写显示矩阵，ffprobe 读到空——这正是「按名字
    假设能行」会踩的坑）；
  - diff 配对在末尾调用既有 `generate-performance-diff-fixture.ps1`，沿用它的哈希契约。
- **自校验**：脚本对每个素材用 ffprobe 核对编码器、1920×1080、请求的帧率与帧数、旋转素材的 90°
  显示矩阵；一个检查都没做就拒绝报成功；写出 `fixtures.manifest.json`（大小/SHA-256/帧数/帧率/
  旋转，并注明哈希描述本机 FFmpeg 构建），最后打印
  `DVS_PERFORMANCE_FIXTURES_READY checks=<n> files=<n>`。
- 证据（3 秒冒烟运行）：8 个素材生成、**24 项自检通过**、diff 契约写出；随后用**产品自己的媒体
  探测**独立验证——`CompareStationCli --probe` 对全部 9 个 mp4 返回 `codec=h264`、退出 0。
  `check-script-integrity.ps1`（51 个脚本）与 `check-hardcoded-paths.ps1`（112 个可执行文件）通过。
- **未验证的部分（如实记录）**：默认 300 秒时长没有实际跑过（冒烟用 3 秒，同一代码路径、仅时长
  不同；300 秒会产出 GB 级素材，不在本轮占用磁盘区间）。第一次真实置备时需按文档跑一次并核对
  `checks` 与清单。
- 代码缺陷 backlog：**空**。
- 需要你决策：门禁是否纳入软件解码路径（PERF-01 记录里的 `!allHardware` 断言）。
- 下一步候选：① 用生成器置备正式素材后跑一次门禁对照（需再一次可见运行与约几分钟编码）；
  ② 启动延迟（需可见运行）；③ 图形/解码侧「慢设备」回退路径（需先有证据）。

## 会话状态（2026-12-01，第八十一批，历史）

- 基线：本轮起点 `f278e00`，当前 `89b1a49`。
- 本轮抽离外壳最后一块被动浮层（`89b1a49`）：演示模式的「恢复药丸」——悬停驱动不透明度、点击
  恢复界面、两段文字——收进 `ChromeRestorePill.qml`，对外三个成员（`active`、外壳的实时文字色、
  `restoreRequested`）；外壳保留**定位**与 chrome 状态所有权。`Main.qml` 6890 行。
  行为不变：objectName、文案、玻璃色、悬停不透明度、z 序都保持，通知栈仍读
  `chromeRestorePill.y/height` 作为沉浸模式下的落点。
- 新增 `ui.ChromeRestorePill.scale-{1,1_25,1_5,2}` 组件契约：随 chrome 状态显隐、胶囊背景必须
  包住标签（防 0 宽度回归）、标签必须点名 H 且不出现已退休的 Tab、点击上报恢复请求且**自己不改**
  chrome 状态。
- 回归：既有外壳的「药丸面积/内容覆盖」契约仍通过；演示模式相关 **10/10** 契约通过；QML 格式/lint
  与 qrc 门禁通过（76 个 QML/JS 文件与 88 条条目一致）；`ui.MainQmlContractTests` **串行 205/205**。
- 未做的判断（有意）：`immersiveWakeStrip` 只有 27 行、无自带外观（一个 HoverHandler + 一条自动
  宽度带），抽离收益低于「不为降低行数而拆分」的门槛，**保留现状**。
- 方法沉淀（组件测试两条，已两次踩到）：① 定位器/锚定布局的尺寸变化必须 `waitForRendering` 后再
  测量或点击；② 合成点击之间不要用「锚在底部」的容器——面板增删会移动整列，测试要固定原点。
- 代码缺陷 backlog：**空**。
- 需要你决策：门禁是否纳入软件解码路径（PERF-01 记录里的 `!allHardware` 断言）。
- 下一步候选：① 用同一夹具测 2/3 源与硬件源对照（需再一次可见运行）；② 夹具素材齐备性文档化；
  ③ 图形/解码侧的「慢设备」回退路径（ID3D11Fence + SetEventOnCompletion，需先有慢设备的证据）。

## 会话状态（2026-12-01，第八十批，历史）

- 基线：本轮起点 `bde3cf1`，当前 `2e05eec`。
- 本轮完成外壳抽离（`2e05eec`）：`Main.qml` 里约 200 行的「瞬态通知通道」——意图提示条、
  运行/排队请求面板、图片打开进度、打开失败提示——连同基于四个同级项算出的定位，收进
  `NotificationStack.qml`。职责划分：**外壳保留舞台几何**（它拥有 viewport / loader / transport），
  只把数值传进去；组件负责四个面板的排布，接收消息目录并上报四个取消/关闭动作。图片打开文案抽成
  外壳函数，避免第二种通知样式再发明第四种说法。`Main.qml` 7089 → 6929 行。
- 无行为变化（objectName、面板顺序、文案、颜色不变；主/次文字色仍由外壳传入）。qrc 已登记
  （75 个 QML/JS 文件与 87 条条目一致），QML 格式/lint 门禁通过。
- 新增 `ui.NotificationStack.scale-{1,1_25,1_5,2}` 组件契约：长拒绝文案在允许宽度内换行且不撑破
  气泡、排队行按**自己的** intent id 取消、全部取消与打开取消都能被上报、可见面板依次堆叠不重叠。
- **过程中两个测试自身的陷阱（已修，值得记）**：① `wait(0)` 不足以让定位器落位，必须
  `waitForRendering`；② 把通知栈锚在**底部**时，面板增删会让整列移动，合成点击就会与重排竞争
  （同一用例时过时不过）——改成锚左上以固定原点后 4/4 稳定通过。这不是产品缺陷，而是测试时序。
- 回归：`ui.MainQmlContractTests` **串行 205/205 通过**。并行 2 job 下
  `CopyComparisonButtonPutsBarePictureOnClipboard` 偶发失败，隔离运行通过；原因与早前手工套件里
  的 `OleSetClipboard ... OpenClipboard` 警告同类——**两个并发测试二进制抢 Windows 剪贴板**。
  CI 口径是并行度 1，因此不改该用例，只记录这条已知的并行限制。
- 代码缺陷 backlog：**空**。
- 需要你决策：门禁是否纳入软件解码路径（PERF-01 那一批记录里的 `!allHardware` 断言）。
- 下一步候选：① 同法抽离「恢复药丸 + 沉浸唤醒条」（外壳最后两个被动浮层）；② 用同一夹具测
  2/3 源与硬件源对照（需再一次可见运行）；③ 夹具素材齐备性文档化。

## 会话状态（2026-12-01，第七十九批，PERF-01 软件解码端到端实测）

- 基线：本轮起点 `ce8a1e6`，当前 `39797a1`（用户已同意一次可见运行，本轮据此完成 PERF-01 的
  软件解码端到端测量，并顺手把门禁对操作者配置的写入治好）。
- **素材与路径**（可复现）：
  - `--ui-performance` 只接受 H.264/HEVC/MPEG-4 Part 2；MJPEG/FFV1 会被直接拒绝
    （`media-error:Only H.264, H.265/HEVC, and MPEG-4 Part 2 source video is supported in v1.`）。
  - 因此用 **H.264 High10（yuv420p10le）** 制造软件路径：编码器受支持，而 NVDEC 不提供 10-bit
    H.264 输出格式 → 解码器回退软件。生成命令：
    `ffmpeg -f lavfi -i testsrc2=size=1920x1080:rate=60:duration=10 -c:v libx264 -profile:v high10 -pix_fmt yuv420p10le -x264-params keyint=60:min-keyint=60:scenecut=0 -preset veryfast out/verification/perf01_soft_h264_high10_1080p60_10s.mp4`
  - 第一次用 4 s 素材 + `--seconds 5` 被判 `playback-ended-before-duration`（夹具校验，非产品缺陷）；
    换成 10 s 素材后正常跑完。
- **实测环境**：Release 构建、真实可见窗口、RTX 4090、120 Hz 输出、单源、`--seconds 5`。
  `all_d3d11va=false`，`per_source_decode[0].backend="software"`，
  `fallback_reason="The decoder did not offer a D3D11VA output format for this stream."`。
- **关键数字**（`DVS_PERFORMANCE_RESULT` 原值）：
  - 播放：`presented_frames=301`、`dropped_frames=0`、`drop_ratio=0`、
    `speed_ratio=0.9992`、`steady_media_us=5,016,667` vs `steady_wall_us=5,020,438`、
    `late_frame_sets=4/301`（1.3%）、`frame_sets_skipped=0`、`cancelled_sets=0`、`failed_sets=0`。
  - 显示节奏：`display_interval_p50=16 ms`、p95 **30**、p99 **31**、max 31，样本 179。
  - 软件解码：`decoder_average_us=4171`、p50 3929、p95 5287、p99 6612、max 23654（10-bit 1080p，
    60 fps 预算 16.67 ms 的约 25%）；`decoder_cache_hit_ratio=0.987`、缓存 111,974,400 B。
  - 呈现链路：`render_frame_to_ack_average_us=376`（max 2229）、`render_ack_backpressure=0`、
    `render_canonical_gaps=0`、`device_loss_reports=0`。
  - UI 事件循环：`ui_loop_gap_p50=1 ms`、p95 **15**、max 25。
  - 逐帧操作：`held_step_p50=31 ms`、p95 32、呈现 298 帧、`sequence_errors=0`、`sequential_ratio=1`；
    `warm_step_p50=30 / p95=31`；`cold_seek_p50=76`；`first_reverse_step_p95=16`；
    jog 6 段：前向 32.3 fps、后向 28.6 fps、`jog_stale_updates=0`。
  - 启动与内存：`open_first_frame_ms=76`、`playback_response_ms=7`、
    `playing_state_notification_ms=1`、`peak_frame_bytes=155,520,000`、
    `peak_working_set_bytes=552,701,952`、线程 84→84、`shutdown_completed=true`。
- **门禁层面的重要发现**（避免误读）：门禁的通过条件里有一条 **`!allHardware → 失败`**，所以任何
  软件解码运行都会 `passed=false` 且 `failure` 字段为空（因为 `failed` 未置位）。本次是**证据运行**，
  不是门禁通过。若希望软件路径进门禁，需要门禁策略决策（放宽该断言，或为软件路径单开一套门槛）。
- **配套修复（`cc9f207` + `39797a1`）**：性能夹具原先用真实每用户设置，打开夹具会把素材写进
  「最近素材/续播」历史。新增 `DVS_PERFORMANCE_SETTINGS_FILE`（走已有的
  `ReviewRuntime::createWithSettingsFile`），门禁脚本把它指向本次运行的日志目录。**已验证**：加了
  覆盖后夹具写出了该文件，而 `%LOCALAPPDATA%\CompareStation\settings.json` 的 SHA-256 与 mtime
  运行前后完全一致；不设覆盖时仍走原默认路径。`check-script-integrity.ps1` 通过（50 个脚本）。
- **回归基线**：本轮收尾在最终树上跑了**全量软件测试**——注册 1680 项、`ctest --preset dev`
  **退出 0、全部通过**，用时 1057.65 s。这是自第七十批（1668 项）以来第一次全量回归，覆盖了其后
  的文件夹对自然序、编辑副本对侧保护、对比图/片段导出保护、问题记录媒体目标保护、配对行徽标间距
  与设置隔离等改动。
- **不构成**的结论：这不是 D3D11VA 硬件解码验收（软件路径），素材为合成 `testsrc2`，单源；
  显示节奏 p95 30 ms 的成因（120 Hz 屏上 60 fps 内容的节拍抖动与 4 个迟到帧组）未进一步拆解。
- 代码缺陷 backlog：**空**。
- 需要你决策：门禁是否要纳入软件解码路径（放宽 `allHardware` 断言或分路径门槛）。
- 下一步候选：① 用同一套夹具测 2/3 源与 H.264 硬件源作为对照（同一会话内 A/B）；② 外壳抽离；
  ③ 设置隔离已在门禁脚本落地，可推进「夹具素材齐备性」文档化。

## 会话状态（2026-12-01，第七十八批，历史）

- 基线：本轮起点 `05b5368`，当前 `a94b9c3`。
- 本轮**没有发现产品缺陷**，是一次有意为之的覆盖面/审计轮，结论同样有用（避免下轮重复）。
- 审计过并确认**已有防护**的路径（逐条看过实现，不是推测）：
  - 时间线悬停预览 `TimelineThumbnailPopup`：由 `PlayerOsc` 用 `Math.max(8, Math.min(width - w - 8,
    pointerX - w/2))` 夹取，贴边不会被裁掉；`y` 在时间线上方，最小窗口下仍有画布空间。
  - 检查器标签条只有「对比/播放/信息」三个短标签，且 `TabBar` 在关闭按钮前铺满，夹取后不溢出。
  - 问题记录行的**用户备注**（可任意长）用 `elide: Text.ElideRight`，不会被无提示裁切。
  - 脏编辑的状态保护已完整：关闭**图片标签**（`closeImageTab`）与关闭**当前任务**
    （`closeCurrentTask`）都会先弹「未保存修改」对话框再返回 false，只有明确放弃才丢弃。
  - 静态扫描「动态文本 + 受限宽度 + 无 elide/wrap」共 11 处命中，逐个人工核对后**全部是误报**
    （静态短文案的条件表达式、按 `TextMetrics.advanceWidth` 精确取宽的数字计数器、按通道列宽
    右对齐的像素读数、下一块才用 `wrapMode` 的状态行）。
- 本轮唯一改动（`a94b9c3`，测试覆盖）：`ClosingADialogReturnsFocusToWhereItWas` 原本只验证
  **一次**开关循环，现补第二轮：从另一个控件打开同一对话框并关闭，要求焦点回到**当前**来源而不是
  上一次的。行为本身正确（未改产品代码即通过），因此这是回归护栏而非缺陷修复——提交说明里也如此
  标注，避免把覆盖度当战绩。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：PERF-01 端到端（等你同意一次可见运行）、DS-03 真机高对比走查、
  A11Y-01 读屏器走查、BP-01 套件时长。
- 下一步候选：① 「几何契约补缺」这条线本轮未再出成果，下一步改为按**真实用户路径**抽样
  （文件夹对工作流的完整走查：选文件夹 → 列表 → 打开对 → 切行 → 导出 → 恢复）；
  ② 设置隔离 + 性能夹具改造；③ 外壳抽离。

## 会话状态（2026-12-01，第七十七批，历史）

- 基线：本轮起点 `3d121a2`，当前 `7a87573`。PERF-01 可见运行仍在等你确认，本轮继续无 GUI 方向。
- 本轮修复的真实缺陷（`7a87573`）**配对列表行内文件名与右侧徽标重叠**：文件名用固定预留
  （行宽 − 36）做省略，而右侧的「大小写冲突 ⚠」与「仅 A / 仅 B」是**文本宽度自适应**的右对齐元素。
  240 px 侧栏实测：名称框右边缘 **230**，冲突徽标左边缘 **189.5**，单侧标签左边缘 **208.0**
  ——长数据集名被省略后直接压在徽标下面。最初只在代码里看到「固定预留 vs 右对齐徽标」这个
  结构性矛盾，未先当 Bug；写成组件级契约后**在不改产品代码的情况下先失败**，才认定。
- 修复：名称框改为「第一个可见徽标的左边缘」让位（无徽标时退回行右边缘），右侧三元素改为互相
  协商而不是各自写死；徽标补上 objectName 供契约定位。
- 证据：新组件测试 `ui.FolderPairSidebar.scale-{1,1_25,1_5,2}` 在旧绑定下以如上数字失败，修复后
  4/4 通过；图片文件夹/工作区契约范围 **31/31**；QML 格式/lint 门禁通过。
- 排除的假设（避免下轮重复）：上一批记录的 ROI 三联布局已有 12 + 8 个用例覆盖；本轮「组件 vs
  测试」比对也确认侧栏此前只有行为契约（行点击、单侧打开），没有几何契约——这正是缺口所在。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：PERF-01 端到端（需你同意一次可见运行）、DS-03 真机高对比走查、
  A11Y-01 读屏器走查、BP-01 套件时长。
- 下一步候选：① 继续用「几何契约补缺」的方式扫其余只有行为契约的列表/浮层组件（如
  `TimelineThumbnailPopup` 贴边弹出、`InspectorTabButton` 长标签）；② 设置隔离 + 夹具改造；
  ③ 外壳抽离。

## 会话状态（2026-12-01，第七十六批，历史）

- 基线：本轮起点 `98c5cce`，本轮**无产品改动**（详见下文负结果）。
- 目标：把 PERF-01 的软件解码端到端验证做成「不干扰前台」的离屏运行。
- 已具备条件：`out/build/dev/bin` 有可运行的应用；用 ffmpeg 生成 1080p60 MJPEG 素材
  `out/verification/perf01_software_1080p60.avi`（21 MB，MJPEG 无 D3D11VA 解码器，走软件路径）。
- **负结果（已证实）**：`CompareStation.exe --ui-performance <素材> --seconds 5` 在
  `QT_QPA_PLATFORM=offscreen` 下**直接 abort**——弹出「Microsoft Visual C++ Runtime Library」错误
  对话框，没有报告输出，`CompareStation.log` 也没有新条目。该对话框占用了用户桌面，已按进程 id
  关闭（先只匹配 `MainWindowHandle` 为空/本进程，未触碰任何其它实例）。结论：**离屏平台不是该
  性能夹具可用路线，不再重试**。
- 副作用核查（重要）：运行前后 `%LOCALAPPDATA%\CompareStation\settings.json` 的 SHA-256 与
  mtime **完全一致**（`F1F13AD9…`/2026-11-30），用户配置未被改动。
- 解除阻塞的前提，逐条确认过：
  1. 夹具目前用真实每用户设置（`rememberMediaPath` 会写入历史），需要设置文件隔离；
     `ReviewRuntime::createWithSettingsFile()` 已存在，只需让性能夹具走它（本轮起草过 9 行 env
     覆盖，但**无法在崩溃的离屏运行里证明生效**，故撤回，不留未验证改动）。
  2. 从 `out\build\dev\bin` 运行必须带 `DVS_DISABLE_SHELL_REGISTRATION=1`，否则会把开发目录注册成
     资源管理器右键命令，覆盖用户的真实安装注册。
  3. 最终仍需要**可见窗口**跑一次（每侧约 5 s、无需交互），属「可能干扰前台」的操作，须用户同意。
- 排除的假设（避免下轮重复）：ROI 三联「全景 + 局部」舞台的**布局并非无覆盖**——
  `tst_roi_triplet_strip.qml` 有 12 个用例（按源数生成窗口、单元覆盖、缩放/过滤、隐藏不暂存、
  letterbox 外框、拖动 ROI 平移、滚轮阶梯等），`tst_stage_states.qml` 另有 8 个状态用例。
- 工具教训：GUI 子系统程序用 PowerShell `&` 调用**不会**回传 stdout/退出码（PowerShell 不等它），
  必须用 `Start-Process -Wait -RedirectStandardOutput/-RedirectStandardError`，且运行后要检查是否有
  残留进程与对话框。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：PERF-01 端到端（需用户同意一次可见运行，或先做设置隔离 + 离屏渲染支持）、
  DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长。
- 下一步候选：① 在没有 GUI 的情况下继续找可验证缺陷（离屏/组件级/CLI 级）；② 设置文件隔离 + 夹具
  改造（为将来 CI 性能门禁铺路，可单测的部分有限）；③ 外壳抽离。

## 会话状态（2026-12-01，第七十五批，历史）

- 基线：本轮起点 `7ba10a6`，当前 `ee0090b`。
- 本轮补齐「写操作保护」这条线的最后一处，并修掉它暴露的可见性问题。
  - `67b1f34`：**问题记录另存可以覆盖媒体文件**。日志是 JSON，而另存对话框除 `.json` 外还提供
    「所有文件 (*)」，目的地可以是素材——可能是正在审查的源；仓库是原子发布，覆盖干净且完整，
    等于把素材换成日志文档。现在 `saveIssues` 直接拒绝媒体扩展名（复用 `application::MediaPaths`
    的判定），并说明原因；它不依赖会话状态，因此连「只是和对话框同目录的素材文件」也保护到。
  - `ee0090b`：**另存结果原来完全静默**。对话框处理器丢弃了 `saveIssues` 的返回值，唯一反馈是
    问题面板内的状态行，面板收起或在别的标签时保存与拒绝都无声。改为走 `saveIssueLogTo()`，
    通过 `showActionFeedback`（与对比图另存同一通道）回显控制器给的原话。
- 证据：单测对 `.mp4`/`.png` 目标均拒绝且文件逐字节不变、`.json` 正常保存；变异（关掉扩展名检查）
  → `saveIssues` 返回 true 且视频字节被替换。契约用例经 QML 走通：`.json` 到达仓库并回显「已保存」，
  `.mp4` 返回 false、仓库零调用、文件不变、回显「不能保存到媒体文件」。为让契约能测保存，测试
  夹具的 issue 仓库换成记录型 double（不落地）。`ui.MainQmlContractTests` **205/205**、
  `ui.IssueLogControllerTests` 11/11；QML 格式/lint 与完整 `format-check` 通过。
- 「写操作保护」类现状：编辑副本（源 + 对侧）、对比图另存（当前源）、片段导出（比较任一源）、
  问题记录另存（任意媒体文件）四处均已覆盖；样本导出写目录、设置写入为内部路径，均无此风险。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 把「保存类动作的可见反馈」当成一个通用契约核对（还有哪些写操作成功后没有回显）；
  ② 外壳抽离；③ P1 组合操作审计。

## 会话状态（2026-12-01，第七十四批，历史）

- 基线：本轮起点 `6e82f92`，当前 `3b8ce55`。
- 继续「写操作必须保护审查素材」这条线，本轮补上第三处（`3b8ce55`）：**片段导出可以覆盖正在
  审查的源视频**。`exportRange` 只校验目标是本地文件，从不与比较源比对；导出器是流拷贝并会
  截断目标，而另存对话框默认就落在源视频所在目录——选中源文件即把被审查的原片替换成它自己的
  缩短片段。修复：控制器拒绝目标匹配已验证比较的**任一**源（不只是时间线主源），在关键帧扫描
  开始前给出明确提示「请选择其他位置：不能覆盖正在审查的源视频。」，路径按清理后的本地形式
  大小写不敏感比较。
- 证据：新增用例同时验证两侧源（`canonical.mp4` 与 `reference.mp4`）都被拒绝且导出器零调用，
  随后正常目标仍能导出。变异（让比较恒不成立）→ 用例失败原文 `Actual: true / Expected: false`
  且 `busy()` 变 true——导出真的会在源文件上启动。`ClipExport*` 全部 **81/81**，C++ 格式门禁
  通过。
- 同类排查（未构成缺陷）：样本（PNG）导出写入的是**目录**，文件名由 `sampleId` 与暂存子目录
  决定，不可能覆盖源文件；问题记录另存是用户自有 JSON，属常规保存语义。
- 工具教训：把不存在的构建目标当成成功——`-Target dvs_clip_export_controller_tests` 实际报
  `unknown target`，而随后的 `ctest` 仍跑旧二进制并「8 项通过」，差点把未编译的新用例当成
  已验证。规则：先确认目标名（`rg add_executable` 或 `-N -R` 看注册表里出现新用例）再宣告通过。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 「写操作保护」类已覆盖编辑副本/对比图/片段导出，可再核对设置与偏好写入是否
  会把素材路径写坏；② 外壳抽离；③ P1 组合操作审计。

## 会话状态（2026-12-01，第七十三批，历史）

- 基线：本轮起点 `9b5a89c`，当前 `e0c6db0`。
- 本轮修复同类 P0 数据安全问题两处：**保存动作可能覆盖审查素材**。
  - `f3f16f5`：编辑副本的「不覆盖源」检查只认识被编辑那一侧的源文件，**比较的另一侧完全没
    有保护**。用户在另存对话框里选中 B 的路径，就会用 A 的编辑结果覆盖被比较的原图。修复：
    `beginSession` 以空保护列表开始，新增 `setProtectedSourcePaths`，`saveCopy` 同时拒绝会话源与
    受保护路径；`ImageWorkspace` 在会话开始后立刻声明另一显示槽的已提交对侧。
  - `e0c6db0`：「另存为对比图」写的是显示结果，但目的地可以是正在审查的源文件——选中即用对比
    截图替换原图。修复：`comparisonSaveTargetIsReviewedSource()` 用共享 `sameLocalPath` 规则
    与 `controller.sourceUrls` 比对，保存对话框在事务写入前拒绝并给出明确提示；控制器保持与会话
    无关。
- 证据：控制器侧变异（setter 不存任何路径）→ `saveCopy` 返回 true 且**对侧文件被创建**；比较图
  侧变异（比较恒假）→ 新契约用例 `actual false vs expected true` 失败。手动工作区套件新增用例
  断言工作区确实把已提交对侧交给控制器（A 槽声明 B，B 槽声明 A）。`ImageEditControllerTests`
  56/56、`ImageWorkspaceManual` 通过、组合运行 78/78 与 58/58；QML 格式/lint、完整
  `format-check` 均通过。
- 工具教训：`edit` 工具改写后有两个文件整体变成 CRLF（`git diff` 警告提示）；提交前统一转回
  LF（仓库用 LF），并复核 `git diff --stat` 仍是最小改动。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 继续「共享约定被局部实现绕过」与「写操作缺少来源保护」两类静态可查的审计；
  ② 外壳抽离；③ P1 组合操作审计。

## 会话状态（2026-12-01，第七十二批，历史）

- 基线：本轮起点 `6be9d1a`，当前 `a4ae4e9`。
- 本轮修复的真实缺陷（`a4ae4e9`）**图片文件夹对按字典序排列，违反 D-013**：视频文件夹列表与
  单图游标都用 `NaturalOrder.h` 的自然序，只有图片「配对」模型仍用大小写折叠的 `QString`
  字典序。帧数据集通常命名 `frame_2 / frame_10 / frame_100`，字典序排成 10、100、2，于是配对
  列表与「下一对」逐行走查会跳着走，而同一素材的单图游标却按自然序走——同一个产品里两种顺序。
  改为 `naturalLess`。
- 同批的配套修复：问题记录里的图片文件夹行号（`rowIndex`）**不是稳定身份**——文件夹增删文件
  或排序改变都会让行号漂移，旧实现直接按行号打开，会打开错误的一对然后放弃恢复。新增
  `ImageFolderPairModel::rowForFileNames(left, right)`（大小写不敏感，空名表示该侧缺失），
  恢复时先用记录的文件名解析行，解析不到才回退到记录行号（保证「文件已不存在」仍以明确失败
  收场而不是重放到别的一对）。
- 证据：单测 `MergePairRowsOrdersFrameNumbersNaturally` 在字典序下失败（第 0 行变成 frame_10）；
  契约用例 `ImageFolderIssueRestoreFindsThePairWhenRowsShift` 先记录第 1 行（frame_10），再加入
  frame_1 使所有行号后移并重载文件夹，然后恢复——只按行号时打开第 1 行 frame_2 并失败，按文件名
  解析时到达第 2 行 frame_10。`ui.MainQmlContractTests` + `ui.ImageFolderPairModelTests` +
  `ui.ImageWorkspaceManual` **221/221**；QML 格式/lint、C++ 格式与 qrc 门禁均通过。
- **工具教训（第二次踩同类坑）**：变异测试的还原方式决定结论是否可信——上一轮是 `Copy-Item`
  保留旧 mtime 导致 ninja 不重编，本轮对**未提交**改动用 `git checkout --` 还原，直接把待验证的
  修复也回滚了（随后按记录重做）。规则：变异前把文件复制到 `out/verification/`，还原用那份副本
  并刷新 mtime；`git checkout` 只用于已提交内容。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 继续核对「共享约定被局部实现绕过」的地方（D-013 这类：自然序、路径比较、主题
  token、objectName 契约），本轮脚本可复用；② 外壳抽离；③ P1 组合操作审计。

## 会话状态（2026-12-01，第七十一批，历史）

- 基线：本轮起点 `29523f4`，当前 `cc43ec6`。
- 本轮修复的真实缺陷（`cc43ec6`）**演示模式的恢复药丸从不绘制**：`chromeRestorePill` 有高度、
  圆角、玻璃底色与边框，但**没有宽度**——`Rectangle` 未显式给宽度就是 0 px，于是底色与边框
  什么都不画，居中的文字行（实测 implicitWidth **172.34 px**）悬在窗口顶边、还整体左偏半个宽度。
  这是 H 隐藏外壳后唯一的常驻返回入口。既有契约只断言可见性与文案，所以 0 宽一直通过。
  修复：`width: restoreRow.implicitWidth + Theme.spaceSection * 2`（胶囊按内容包裹，左右各 16 px）；
  契约补上缺失的几何断言（必须有面积、必须不窄于内容行）。修复前新断言失败原文：
  `actual: 0 vs 1` 与 `actual: 0 vs 172.34375`；修复后演示模式相关契约 **10/10**，
  QML 格式/lint 与 C++ 格式门禁均通过。
- 同类机制排查：对 `src/ui_qml/qml` 全部 QML 扫描「有子项但既无 width/height/implicit/anchors.fill
  的 Rectangle/Item 容器」，仅 5 个候选且均已定性——4 个是组件根（`ImageWorkspaceShortcuts`、
  `ReviewInputDialogs`、`ReviewShortcuts` 持 Shortcut/对话框、`WorkspaceDropOverlay` 由调用方
  `anchors.fill`），1 个是 `InspectorTabButton` 的焦点环（`anchors.fill` 在下一行，正则误报）。
  该类缺陷目前只有恢复药丸一例，已消除。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 继续「有容器无尺寸 / 有文案无包裹」这类静态可查的表现缺陷扫描（本轮脚本可复用）；
  ② 外壳抽离（通知栈需先设计 API）；③ P1 组合操作审计。

## 会话状态（2026-12-01，第七十批，历史）

- 基线：本轮起点 `1aeb125`，当前 `860a6f8`。
- 本轮完成一次低风险抽离（`860a6f8`）：`Main.qml` 顶层的拖放遮罩（32 行纯表现：强调色边框 + 两条
  意图文案）抽成 `WorkspaceDropOverlay.qml`，对外只有 `active` + 三个颜色共四个属性；`DropArea`
  仍由外壳持有，遮罩不接收事件。无行为变化：objectName、文案、填充与 z 序保持。已登记模块 qrc
  （`check-qml-resources`：74 个 QML/JS 文件与 86 条 qrc 条目一致），新增
  `ui.WorkspaceDropOverlay.scale-{1,1_25,1_5,2}`（可见性跟随拖拽、不吃拖拽事件、两条意图文案、
  960×640 最小窗口内不溢出、边框跟随强调色）；QML 格式与 lint 门禁通过。
- **全量套件在最终树上通过**：`ctest --preset dev` 退出 0，注册 **1668** 项，仅 6 项跳过
  （`DVS_GPU_UPLOAD_BENCHMARK` 基准 + 5 项既有的环境依赖跳过：GameDVR 精确解码、用户 PNG、
  JPEG 质量、两个图片文件夹对模型样本），用时 1043.9 s。这是自 `0f65658`（1652 项）以来第一次
  全量回归，覆盖了本轮之前的抽离、芯片焦点修复、诊断卡头部修复与上传等待修复。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 继续外壳抽离（`Main.qml` 顶层还剩通知栈、恢复药丸、沉浸唤醒条；通知栈依赖四个
  同级几何，需把几何算在外壳、组件只接数值，属中等风险）；② P1 组合操作审计；③ PERF-01 端到端。

## 会话状态（2026-12-01，第六十九批，历史）

- 基线：本轮起点 `8d03a31`，当前 `c6007a7`。
- 本轮**未发现新产品缺陷**，补了一条用户动作的测试缺口（`c6007a7`）：导出取消按钮此前只有
  写入器侧的协作取消与临时文件清理用例，控制器这一半（取消标记→worker 报 kCanceled→回到空闲、
  状态为「已取消导出，未生成文件。」、无失败详情与输出路径、下一次导出仍可进行）没有测试。
  新增门控导出器把 worker 卡在关键帧扫描里，使「取消」先于「放行」严格有序；三个用例覆盖
  扫描期取消、取消后立即再导出、空闲时取消无副作用。变异验证：去掉 `cancelExport()` 的
  `cancel_.store(true)` 后，扫描期取消用例失败（observedCancel=false、状态为已完成、输出路径非空）；
  还原后 `ClipExport` 套件 **80/80**，新用例连跑 5 次稳定，C++ 格式门禁通过。
- **工具教训（本轮踩到的坑）**：变异测试用 `Copy-Item` 还原源码会保留备份文件的旧 mtime，
  ninja 因此认为目标已是最新、继续链接**变异后的对象**，表现为「直接跑通过、ctest 失败」的
  假抖动。还原源码必须用 `git checkout -- <file>` 或改 mtime 后再构建；否则任何 A/B 结论都不可信。
- 顺带排除（记录以免重复）：`tests/component/ui/qml` 的测试文件不在 QML 格式门禁内，但把 30 个
  文件纳入门禁需要重排其中 19 个，属无关格式化，不做；`EmptyReviewView`、`TabbedInspector`、
  `ClipExportDialog` 的长文本/小窗口布局均已有 elide/wrap/滚动或按高度缩放处理，未发现同类溢出。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① `Main.qml` 外壳接线拆分（高风险，需完整回归）；② 继续 P1 组合操作审计
  （如导出中切换素材、编辑中切换标签的终态）；③ PERF-01 端到端验证。

## 会话状态（2026-12-01，第六十八批，历史）

- 基线：本轮起点 `d8a8f7c`，当前 `0f2dcb5`。
- 本轮修复的真实缺陷（`0f2dcb5`）**诊断卡头部按钮跑出卡片**：附近帧诊断卡是固定 720 px 浮层，
  头部用「`width - fixedContentWidth` 计算弹簧」右对齐三个动作按钮。弹簧只能缩到 0，缩不了子项：
  跨会话记录（加载上次会话保存的问题记录后必然出现「跨会话记录」徽章）时固定内容实测 775 px，
  内宽只有 700 px，`收起` 按钮落在卡片右侧 73 px 处（悬浮在视口上），`折叠` 也出界 5 px；同会话
  但帧号较长时已吃掉 10 px 内容边距。改为 `RowLayout`：锚点读数与缩略图源标签占用剩余宽度并省略，
  标题与按钮保持原尺寸，徽章按文本定宽；所有头部状态都结束在卡片内边距处。证据：修复前探针
  （跨会话）close right=912.9 vs 卡片右边 840，修复后 830。新增
  `ui.NearbyFramesCard.scale-{1,1_25,1_5,2}`（每档 4 例，覆盖跨会话/长帧号/连续帧/徽章+连续帧
  四种状态 + 最小窗口内 + 胶片条不压头部）；变异验证：把读数与标签的最小宽度钉成隐式宽度后，
  用例在「nearbyFramesCloseButton overflows the card's right edge: 846 > 840」失败。既有的
  `NearbyFramesCardOpensFromIssueLogAndExposesDiagnosticFilmstrip` 里「可见子项 ≥ 6」的守卫改为 ≥ 5
  （头部不再有弹簧子项，基线是标题+读数+三个按钮，缩略图控制器存在时再加源标签），其溢出断言不变。
- 同时确认的**否定结果**（避免以后重复排查）：除 `GpuTransferActor` 外，产品代码里没有别的逐帧
  1 ms 轮询——`ReviewPreferencesController` 的 1 ms 只在关停保存的兜底循环里，`StartupRequestBroker`
  的 10 ms 只在启动选举，`D3d11SourcePixelProbe` 的 100 µs 轮询只属于同步测试包装（渲染路径用
  DO_NOT_WAIT 异步 poll），`DirectCompare` 的是测试替身。
- 验证：卡片相关 **14/14**（`ui.NearbyFramesCard` 4 档 + 5 个主窗附近帧契约 + 问题记录面板与抽离
  组件）；`format-check-changed` 1/1 clean；`NearbyFramesCard.qml` 的 `qmllint --max-warnings 0`
  退出 0；QML 格式检查通过。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长、PERF-01 的
  软件解码端到端验证（需 Release + 无 D3D11VA 解码器的素材 + 强制软件路径开关）。
- 下一步候选：① 继续同类几何审计（浮层/固定宽度组件：导出对话框、检查器行、任务标签）；
  ② `Main.qml` 外壳接线拆分（高风险，需完整回归）；③ PERF-01 端到端验证。

## 会话状态（2026-12-01，第六十七批，历史）

- 基线：本轮起点 `4595a1e`，当前 `df2f7db`。
- 本轮成果（PERF-01，性能方向，带同机 A/B）：
  - `6871a5b` 新增真机上传基准（`DVS_GPU_UPLOAD_BENCHMARK=1`，默认 skip）：真硬件 D3D11 设备、
    2×1920×1080 NV12、120 帧组，输出 actor 自身计时与同序列的分阶段分解（创建/map+拷贝/入队/
    fence 等待），并打印适配器名与系统定时器实测值，避免把别处的数字当成本机证据。
  - 测量结论：创建 146 µs/源（1.7% 帧预算）、map+拷贝 442 µs、入队 92 µs、fence 等待 14,576 µs；
    同进程 `sleep_for(1ms)` 实测 15,318 µs，而 yield 轮询下 fence 只要 268 µs → 瓶颈是等待粒度，
    不是资源池化。
  - `df2f7db` 修复：`waitForFences` 先 yield 自旋至多 1 ms 再回退到原有可取消粗等待，取消检查
    每轮不变。A/B：`transfer_us` 12,868 → 1,065（77% → 6.4% 帧预算）、`publish_us` 中位
    12,905 → 917。
- 验证：`platform.GpuTransferActorTests|ComparisonSurfaceWarpTests|GraphicsDeviceBrokerTests`
  **72/72**；`format-check-changed` 2/2 clean；`lint-changed` 报告 0 个可 lint 的改动文件
  （platform_windows 与 tests 按既有规则不在 clang-tidy 范围，`/W4 /WX` 编译通过）。
- **未验证**：真实播放会话中软件解码源的端到端帧率/延迟（需要一份无 D3D11VA 解码器的素材，
  如 FFV1/MJPEG，并接一个强制软件路径的开关）；ID3D11Fence + `SetEventOnCompletion` 事件等待未做。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长（结构性）。
- 下一步候选：① 用 FFV1/MJPEG 素材 + `--ui-performance` 做软件解码端到端验证；② 继续 UI
  可达性审计（其他固定尺寸预算/浮层/滚动容器组件）；③ `Main.qml` 外壳接线拆分（高风险，需完整回归）。

## 会话状态（2026-12-01，第六十六批，历史）

- 基线：本轮起点 `d67748d`（工作区干净），当前 `e8f10fb`。
- 本轮修复的真实缺陷（每条都有修复前失败、修复后通过的证据）：
  - `9e9292c` **问题记录面板命令溢出**：关闭按钮用 `parent.width - 160` 硬编码弹簧，在所有窗口
    宽度下都比面板右边多出 18 px（960 px 宽时越过窗口 2 px）；列表高度写死
    `parent.height - 120`，命令行因此比内容底边低 4 px，状态/错误行换行后在 640 px 最小高度下
    再下沉 44 px（离开面板底边 34 px）。改为 `ColumnLayout`：标题与关闭按钮各自锚定，状态/错误
    行填宽换行，列表 `Layout.fillHeight`，命令行恒定贴在面板底边上方 10 px。新增
    `ui.IssueLogPanel.scale-{1,1_25,1_5,2}`（每档 7 例，几何用场景坐标断言）。
  - `0b1fb7a` **A/B 芯片点击后不回交键盘**：抽离时 `ImageSourceChip` 重复声明
    `property Item focusTarget`，遮蔽了 `ReviewActionButton` 的同名属性，基类的点击后回交读到
    自己的 null，键盘留在芯片上——下一次 Space 再次触发芯片而不是切换 A/B（抽离前实例直接绑
    基类属性，行为正确）。删除遮蔽声明与自绑定；`tst_extracted_components.qml` 增加真实鼠标
    点击用例，把遮蔽属性加回去该用例即失败（变异证据）。
  - `2836f1c` / `e8f10fb` **QML lint 门禁在 HEAD 是红的**：`dvs_lint_qml`（`--max-warnings 0`）
    在 `d67748d` 上失败——`CompactMoreMenu.qml` 148 处未限定 `context.*`、`WipePane.qml` 4 处
    对 `Item` 读 `drawX/drawY/drawWidth/drawHeight` 动态属性、`ImageSourceChip.qml` 1 处属性遮蔽。
    前两处按仓库既有写法修正（`menu.context.*`；`var` 动态契约），遮蔽随 `0b1fb7a` 消失；
    现在全树 `dvs_lint_qml` 通过（只剩 `IssueLogPanel.qml` 的「未使用 import」Info，不触发
    `--max-warnings 0`）。修复前日志：`out/verification/lint-qml-20261201.log`。
- 验证范围：最终树（`bd2fec1`）上 `ui.MainQmlContractTests` **202/202**；
  焦点/芯片批次 12/12（含 `ui.ImageWorkspaceManual`）；擦拭/紧凑档批次 13/13；
  `ui.ExtractedComponents` 9/9（Basic 与 Windows 两种样式）；`ui.IssueLogPanel` 4 档 DPI 全过；
  `dvs_format_check_qml` 与 `dvs_lint_qml` 全树通过；改动文件单独 `qmllint --max-warnings 0` 退出 0。
- **未跑**：完整 `lint`（C++ clang-tidy，477 文件）与全量套件；本轮只有 QML 与测试改动，按
  影响范围选择定向验证。全量套件基线仍是 `0f65658` 的 1652/1652。
- 代码缺陷 backlog：**空**（本轮发现的三类缺陷都已修复并留证）。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长（结构性）。
- 下一步候选：见[改进候选清单](improvement-candidates.md)。本轮揭示的共性是「组件抽离引入的
  隐蔽契约破坏」——重复声明基类属性、硬编码布局算术、抽离后没跑 lint 与组件级几何用例。下一次
  抽离（`Main.qml` 外壳接线）应在提交前跑 `dvs_lint_qml` 与组件级几何用例。
- 文件规模（第六十七批盘点，总行数）：`Main.qml` 7215、`ImageWorkspace.qml` 6623、
  `ComparisonViewport.qml` 2170、`ImageViewport.qml` 1522、`TabbedInspector.qml` 1286、
  `TransportBar.qml` 1181、`PlayerOsc.qml` 1086、`CompareModeBar.qml` 1040。
  下一个拆分候选是 `Main.qml`（外壳、菜单与快捷键都在里面），但它需要独立线程和完整回归，
  不适合在收尾轮里顺手做。

## 会话状态（2026-12-01，第六十五批，历史）

- 本会话修复的真实缺陷：帮助浮层小窗口溢出、菜单封顶读父项高度导致全部菜单被压到 160 px、
  帮助重开后焦点丢失、连续播放分段仍吃 Space。每条都带负向控制（去掉修复即红）。
- 组件抽离：探针十字线、A/B 芯片、擦拭半屏、紧凑溢出菜单、问题记录面板（CQ-01b 收口，
  `ImageWorkspace.qml` 7173 → 6623 行；`Main.qml` 7215 → 7052 行），并新增
  `ui.CompactMoreMenu` / `ui.ExtractedComponents` 两个组件级 QML 用例。
- 验证：**全量套件 1652/1652 通过**（`-j 2`，920 s，`0f65658` 上跑）；抽离问题记录面板后，
  `ui.MainQmlContractTests` 202/202、`Ui` 747/747、`Shell` 87/87、`Build` 20/20 在 `c8e0dd4`
  上重跑通过；`CompareStationCli --startup-check` 退出 0；启动到首帧 warm ≈ 1.74 s
  （三次 4123/1745/1732 ms，见改进候选第 7 条）；键盘/焦点契约与矮窗口审计清单已成文。
- 顺带修复：两个 persistence 夹具的临时目录只按 gtest 随机种子命名，而 CTest 会把同一二进制的
  两个用例作为两个进程并行跑，种子相同导致一方 TearDown 删掉另一方的目录；现在追加
  `std::random_device` 值（`0f65658`）。
- 代码缺陷 backlog：**空**。
- 需要外部条件才能推进：DS-03 真机高对比走查、A11Y-01 读屏器走查、BP-01 套件时长（结构性）。
- 下一步：等业主对 DS-03 的 A/B 决策，或从[改进候选清单](improvement-candidates.md)里选一条线程；
  不要为了“有事做”加功能。
- 文件规模（第六十七批盘点，总行数）：`Main.qml` 7215、`ImageWorkspace.qml` 6623、
  `ComparisonViewport.qml` 2170、`ImageViewport.qml` 1522、`TabbedInspector.qml` 1286、
  `TransportBar.qml` 1181、`PlayerOsc.qml` 1086、`CompareModeBar.qml` 1040。
  下一个拆分候选是 `Main.qml`（外壳、菜单与快捷键都在里面），但它需要独立线程和完整回归，
  不适合在收尾轮里顺手做。

## 当前缺口

| ID | 状态 | 问题、下一步与退出依据 |
|---|---|---|
| 起播 UI 响应 | 单源长 GOP 短测通过 | 四逻辑 CPU、Debug、D3D11VA 下，原版两轮响应为 146、133 ms。两次 GUI 事件追踪均发现，打开文件夹时，隐藏的历史页仍花约 54 ms 创建列表项。改为首次打开历史页时创建，之后保留导航位置。去掉追踪后，同一素材三轮响应为 88、88、70 ms，均低于 100 ms 门限。原版记录在 `out/verification/20261128-ui-proportions/ui-play-response-*-stderr.log`；事件时间线和修后数据在 `out/verification/20261128-image-review/ui-events-*.json` 与 `lazy-history-*-stderr.log`。后续双源和三源 Release 五分钟测试的起播响应分别为 10、14 ms。 |
| DPI-01（原 10-24 P0） | 源码已修，待实机验证 | 原实现 `Main.qml` 写死 1440×900、最小 960×640，未按可用屏幕几何钳制；可用区更小时窗口原点为负、底部控件被裁（10-25 取证更正见下）。2026-11-01 改为由 `LayoutMetrics.fitWindowToScreen(Screen.width, Screen.height, 1440, 900, 960, 640)` 派生尺寸与两个下限，`DesktopApplication` 的跨屏居中同时钳制在可用区内；纯函数用例 `tst_layout_metrics.qml::test_window_fit_keeps_the_frame_inside_the_screen`。**仍待**自然启动、不同启动入口、100–200% 缩放与多屏的真实环境复核；测试宿主的样式/DPI 截图不能替代 |
| EX-01 / EX-02 / F03 | 双源与三源五分钟硬解、三源相邻帧往返已验证，分账待补 | 2026-11-28。单源跳转和连续倒退会保留已解出的相邻帧，并按字节和原生解码表面数限制占用。1080p60、GOP 240 的两轮首反步 P95 为 18／16 ms，基线唯一完整一轮为 172 ms；持续倒退为 22.49／21.07 帧每秒，基线为 20.15／22.41。两种 GOP 共 80 次首反步全部呈现正确帧号，表面耗尽为零。长 GOP 松手 P95 为 67／388 ms，一轮启动响应超限。双源和三源五分钟 Release 门限现已通过，连续倒退分别从 10.75、8.07 提升至 40.28、22.68 帧/秒，预算分账与实屏体验另验。见[缓存路线及实测表](../plans/cache-first-roadmap-2026-10-20.md)。 |
| ENG-01（10-18 审计遗留） | 源码已修，待实机验证 | `RenderPublishResult` 现区分 `Closed`／`DeviceUnavailable`／`StaleContext`／`InvalidSet`，`graphics/D3d11RenderChannel.cpp` 逐项映射 `GpuTransferSubmitResult`；`PlaybackCoordinator` 三处 publish 失败改走 `renderPublishError`：设备不可用→`kGraphicsUnavailable`、换代或关闭→`kGraphicsDeviceLost`、帧组不可用→`kMediaDecodeFailed`，操作标为 `kFramePresentation`。图形类错误会被 `handleGraphicsReady` 清除，设备恢复后不再常驻。锁定测试：`application.PlaybackCoordinatorTests.DeviceUnavailablePublishKeepsItsReason`、`.StalePublishContextIsReportedAsDeviceLost`、`platform.D3d11RenderChannelTests.KeepsTheActorReasonInsteadOfCollapsingEveryFailure`。**仍缺**：真机 TDR 复核；跨代 publish 仍按一次失败终止本轮播放，没有自动重试或续播（恢复需用户再触发） |
| ENG-02（10-18 审计遗留） | 缓存及呈现已通过硬件换代验证，系统驱动重置待验 | 2026-11-28，在同一会话内创建第二个 D3D11 设备，验证两条 D3D11VA 恢复路径：双源再次请求带 +1 帧映射的原帧组，单源退回仅存于解码缓存的前一帧。旧版在两种情况下均交出第一台设备的纹理，渲染未完成。修复后首次请求即得到新设备纹理，源帧号、PTS 和离屏呈现 ACK 均正确。旧代请求以 `Superseded` 结束，全软件帧组可跨代复用。另一条实测先在无设备时用软件解码，收养设备后第一次请求缓存范围以外的帧即得到新设备的硬件纹理。回归见 `media.SoftwareDecoderHardwareTests.Rebuilds*` 、`StartsHardwarePlaybackAfterOpeningWithoutAGraphicsDevice` 和 `SoftwareFrameSetSurvivesAGraphicsGenerationChange`。系统发生真实 TDR 后，Qt 场景图能否及时提供替代设备，仍待实机验证。 |
| ENG-03（10-18 审计遗留） | 已解决（2026-11-26） | `FileAssociationRegistration` 注册写入后的回滚记录分配、`WindowsPaths` 构造路径异常时的 `CoTaskMem` 释放曾有异常安全风险。按当前实现补故障注入后定性；不因普通成功路径测试而关闭 |
| S03 / EX-05 | **已修复，待真机确认**（2026-11-27，`9506a97`）：推理移入 `QThreadPool`，代次校验用 `revision()`，过期结果丢弃并提示；异步端到端与真机权重未验证，`clang-tidy` 未跑 |
| V04（路线） | 工作区已实现，真实操作体验待验 | 2026-10-27 新增「与原图比较」：独立临时 RGBA8 快照，A 原图、B 含标注结果，同版复用、新版隔离；沿用任务数/工作集预算。像素、版本隔离、预算失败与主窗接线已有行为测试；见[实施方案](../plans/ux-continuity-2026-10-27.md)。快照不直接持久化问题记录，保留原图不可变 |
| SCRUB-01 | 拖动提交次数、预览图与帧号已验证 | 拖动只更新时间线预览，松开提交一次定位。`tst_player_osc.qml` 用鼠标事件核对提交次数。2026-11-30 的主窗回归覆盖悬停不动时从邻近视口取样切换到主源精确图，核对画面像素、帧号和来源。快速往返只保留最后一次有效抓图，已失效的视频代次无法通过旧缩略图 URL 读取新视频的同号帧。 |
| A11Y-01 | **位置值已提供**（2026-11-26） | 时间线的 `Accessible.description` 现为绑定：有帧时返回「第 N / M 帧」（N 由 `progress × (totalFrames−1)` 计算，随播放头变化），无帧时返回「尚无帧」；`Accessible.role` 仍为 Slider、名称为「视频时间轴」。用例 `tst_player_osc.qml::test_timeline_exposes_the_current_frame_to_a_screen_reader` 断言 0 → 第 1 帧、1 → 第 300 帧、无帧 → 尚无帧；注入空描述后该用例失败。**仍缺**：真实读屏器（NVDA/讲述人）与系统高对比度走查、触摸路径 |
| A3（旧界面收口） | 已解决（2026-11-26） | 见本文件后段 A3 条目：
oticeWidth 与右对齐构造保证不重叠，钳制有用例与反例 |
| A-01 | 持续维护 | 保留分层、单一协调循环、完整 FrameSet、呈现 ACK 与异步身份。Facade 已是 playback/comparison/shell 三 capability 组合；其余 `var` 服务按功能迁移为类型化接口，不为局部修复强制全量重构。见 [ADR 0006](../adr/0006-qml-type-registration.md) |
| PERF-01（2026-10-28 性能批次；2026-12-01 测量并修复等待窗口） | **已修复**（`6871a5b` 基准 + `df2f7db` 修复） | **实测**（RTX 4090、dev preset、2×1920×1080 NV12、120 帧组；`DVS_GPU_UPLOAD_BENCHMARK=1`）：资源创建 146 µs/源（1.7% 帧预算）、map+memcpy 442 µs、入队 92 µs、**fence 等待 14,576 µs**；同进程 `sleep_for(1ms)` 实测 15,318 µs（Windows 系统定时器量化），而 yield 轮询下 fence 本身只要 268 µs。根因不是池化，而是**发布前的 1 ms 条件变量等待被量化成整个定时器 tick**。修复：`waitForFences` 先 `yield` 自旋至多 1 ms，再回退到原有可取消的粗等待。A/B：actor `transfer_us` 12,868 → 1,065（77% → 6.4% 帧预算），`publish_us` 中位 12,905 → 917；72/72 相关平台用例通过。**结论**：staging/查询池化只值 ~1.7% 帧预算，不做；ID3D11Fence + `SetEventOnCompletion` 可作为慢设备回退路径的后续优化。**没有加时间阈值断言**：CI 的 WARP 机器上 fence 可能超过 1 ms 自旋预算，阈值测试会变成假门禁；验证由基准（人工跑、只打印不断言）与既有正确性用例承担。**未验证**：真实播放会话（`--ui-performance`）中软件解码源的端到端帧率与延迟——需要一份无 D3D11VA 解码器的素材（如 FFV1/MJPEG）并接一个强制软件路径的开关 |
| PERF-02 | 待决策/待证据 | 协调层播放期前视深度恒 1 帧，`PrefetchScheduler::duringForwardPlayback`（3 帧前视）是死代码。exactPrefetchWindow 注释记录过投机解码引发 DecoderReopen（kind 11）风暴的教训；加深须以 fps 阈值+队列空闲为前提并用 kind 11 计数验证，先补恢复期 trace 证据 |
| PERF-03 | **已确认设计，按现状保留**（2026-11-27）：满队等待是刻意承诺（关键事件不丢），消费端是协调器自有线程，测试不可达；若需改进只加"等待计数"可观测性，不改投递语义 | `postCritical` 满队（256）阻塞等待把唯一的节奏定时器线程与 ACK relay 变成队头阻塞点。改投递语义须保持 DeadlineElapsed 至少一次送达且不得与 postRealtime 单槽混用 |
| PERF-04 | 待增强 | 测量工具缺口：通用 profile 无交错 A/B 入口（run-t5-gate-ab.ps1 范式未推广）、gate 结果不落机器可读 JSON、物理呈现层无采样（0.5% 掉帧门只覆盖应用 ACK 口径，与 V-01 相邻）、基础素材无哈希 contract、UI 响应门实际只有 play 一个样本。定位为门禁/发布证据增强，不进日常开发循环 |
| ENG-04（2026-11-01 复核） | 源码已修 | `application::IRenderChannel::clear` 改为 `[[nodiscard]] bool`：`graphics/D3d11RenderChannel.cpp` 原样返回 actor 的 `clear`（无 actor 时为 false），协调层六处调用显式 `static_cast<void>` 并注明「拒绝即无 scope 可作废」，三个测试假通道与 `DirectCompare` 的 `CapturingRenderChannel` 同步返回 true。`platform.D3d11RenderChannelTests.KeepsTheActorReasonInsteadOfCollapsingEveryFailure` 断言同一 scope 只能装一次墓碑（先 true 后 false）。**2026-11-26 复核结论：不需要改动。** 协调层三处 `clear` 调用（`PlaybackCoordinator.cpp` 1029／1273／1569）忽略返回值的理由是「拒绝即无 scope 可作废」——`false` 只表示当时没有可作废的呈现作用域，**不表示陈旧画面被保留**，因此不携带任何用户可见信息。清屏**动作本身**已有覆盖：`PlaybackCoordinatorTests` 六处 `waitForClearCount(1U)`（失败、停止与暂停路径）。将来若真需要区分「作用域存在但墓碑失败」，那是一个新的端口语义，不能复用这个布尔值 |
| ACK-01（2026-11-01 复核） | 源码已修，缺针对性反例 | `retryPendingAcknowledgement`（`graphics/D3d11ComparisonRenderer.cpp`）在重试仍遇 `Full` 时重新调用 `notifyAckBackpressured()`：此前只有首次路径通知，重试那次留着 pending 却不重排重绘，暂停或逐帧时没有新帧触发下一次重试，协调层要等满五秒的呈现超时。已修，**并已有反例**（2026-11-26）：`platform.ComparisonSurfaceWarpTests.RetryReportsBackpressureAgainWhileTheAcknowledgementQueueStaysFull` 灌满 4 槽（`PresentationAckMailbox::kCapacity`）后连续两次 draw，断言首次拒绝背压为 1、重试仍满时为 2；注入验证——删掉重试分支的 `notifyAckBackpressured()` 后该用例失败（实测 1，期望 2），还原后通过 |
| 三路播放呈现超时 | 已观察一次，原因待定位 | 2026-11-30，`0f7af32`、Release、3×1080p60。约 28.4 秒后第 1,703 个播放帧组已确认呈现，随后五秒未收到下一帧的呈现确认。共记录 1,705 次帧组发布通知、1,704 次确认入队并取出，设备丢失和 ACK 队列满均为零。同一版本随后的带追踪和不带追踪两轮均完成五分钟。旧追踪在约第 4,093 帧填满。`2f9294c` 将性能测试的文件追踪交给后台采样线程定期写出，五分钟内的 18,001 个帧组均可从就绪逐帧追到提交，零事件溢出。另用 WARP 验证：只发布一个帧组，初次绘制遇到帧邮箱竞争，释放后无需新操作即可收到同一请求和帧号的 ACK。移除生产重绘请求后，该用例在等待 ACK 时失败。若超时再次出现，检查最后一组的发布、绘制、ACK 入队与协调器确认。原始失败和三次复测见 `out/verification/20261130-review/three-{final-300s,traced-300s,repeat-300s,complete-trace}*`。 |

**三路呈现超时复测（2026-11-30）。** 四秒素材提前结束八秒测试时，旧报告将 240 次发布记成零并显示
100% 掉帧。`5d3f3d9` 保留了 240 次发布、预热后的 118 次呈现和三路共 720 次解码，并报告提前结束。
一秒素材在预热内结束时，丢帧率为未测量。`e0bd7ad` 将画面同步时的丢帧读取改为单次原子读取，
确认线程也只在首次投递时记录线程身份。修改前后各跑一次三路 1080p60 五分钟门禁，
两轮均有 18,001 个帧组，逐帧核对就绪、发布、绘制开始、确认入队、协调器确认、提交六个阶段均有记录。
最终版起播响应 10 ms，跳转 P95 为 197 ms。两轮 GUI 帧间隔 P99 均为 21 ms，偶发超时原因仍待定位。
原始报告和追踪在 `out/verification/20261130-presentation/`。

### 2026-11-25 全面体验审计新增缺口

五路并行只读审计（视频交互/图片交互/设计语言/代码质量/流程测量）发现，组织者已抽样复核。
执行计划与分批见 [ux-polish-2026-11-25](../plans/ux-polish-2026-11-25.md)；下表只登记 P0/P1，
P2 打磨项在该计划内跟踪，不逐条展开。

| ID | 状态 | 问题、下一步与退出依据 |
|---|---|---|
| IMG-01 | 已修复，待真机走查（P0） | 2026-11-25 修复：Ctrl+Z/Ctrl+Shift+Z/Ctrl+Y 键盘入口+门控+步骤名提示+帮助表；验证 `ui.ImageWorkspaceManual`（50 例）、`ui.MainQmlContractTests`、`ui.player_osc` 全绿（184/184，日志 out/verification/2026-11-25-batchA/）。原缺口：图片撤销/重做无键盘入口：`src` 下 `StandardKey.Undo/Redo`/`Ctrl+Z`/`Ctrl+Y` 零命中；`ImageEditController` 的 `undo()/redo()` 与 `undoLabel/redoLabel`（`ImageEditController.h:45`）早已就绪但 QML 零消费。下一步：补快捷键+门控（仿 `wipeKeysActive`/`popupInputContext`）+进 ShortcutCatalog；验证 `tst_image_workspace_manual` 三例（撤销/重做/文字框聚焦不吞键）|
| VP-01 | 已修复，待真机走查（P1） | 2026-11-25 修复：`TimelineTracks.dragging` 经 `PlayerOsc.scrubbing` 透出，`Main.timelineDragging` 改绑定；拖动态播放头/帧读数/时间码/「松开跳转」恢复跟随；验证 `ui.player_osc` 真实鼠标按下/释放用例 + `ui.MainQmlContractTests.TimelineScrubDrivesThePlayheadAndTheReadouts`，184/184 全绿。原缺口：`Main.qml:706` `timelineDragging` 全仓无赋值点（死属性），`TimelineTracks.dragging`（:15）未透出：拖动 scrub 期间主播放头/时间码/帧读数/「松开跳转」冻结。下一步：透出 scrubbing 信号并绑定预览帧；验证 `tst_player_osc`/主窗契约+人工拖动 |
| IMG-02 | 已修复，待真机走查（P1） | 2026-11-25 修复：分割线/淡化浮层 `onExited` 改调 `control.clearImageHover()`（与槽位视口同路径）；验证 `ui.ImageWorkspaceManual.test_overlay_exit_hides_the_crosshair`（wipe+fade 两模式）。原缺口：分割线（`ImageWorkspace.qml:6073`）与淡化（:6294）浮层 `onExited` 不清 `hoverPoint`，十字线离画布后冻结，违反产品 §4 明文（visual-review.md:89）。一行修复：改调 `control.clearImageHover()`；验证两种模式离画布用例 |
| IMG-03 | 已修复，编码器半程待有 JPEG 插件的构建（P1） | 2026-11-25 修复：`saveCopy` 增 `jpegQuality` 参数（默认 `kDefaultJpegQuality=90`、钳制 0-100、状态行回显质量）；JPEG 目标先弹质量选择对话框（0-100 滑杆+白色合成说明+记住上次选择），PNG 直存不受影响。验证 222/222（`ImageWorkspaceManual` 弹窗接线用例+`ImageEditControllerTests` PNG 半程）。**本机构建无 Qt JPEG 插件**，编码器侧（低质量更小/默认=90/钳制）用例如实 GTEST_SKIP，需在有插件的构建上补验。原缺口：JPEG 另存无质量控制：`output.save(&file,"JPEG")` 不传 quality（Qt 默认约 75），白色合成底与质量均不可见不可控 |
| IMG-08 | 已修复，待真机走查（P1） | 2026-11-26 修复：放大画面后方向键平移（纯键 10% 归一化/缩放、Shift 加倍，方向=视野移动方向，调用 `panBy` 时取反）；该轴无溢出时保留原有翻页含义（`imagePanHasSlack` 用视口内实际绘制尺寸判断，避免"改了 pan 值但画面不动"的死键）；放大态 PageUp/PageDown 接管上一对/下一对；触界复用 notice 提示「已到画面边缘」；帮助表同步为「方向键：放大后平移画面；整幅可见时切换上一对 / 下一对图片」并新增 PageUp/PageDown 行，`MainQmlContractTests.ImageShortcutHelpDescribesTheRealEntries` 新增两条断言。验证：`ui.ImageWorkspaceManual` 全绿（`out/verification/2026-11-26-img08/run3.log`）、`dvs_format_check_qml`+`dvs_lint_qml` 通过（同目录 `qml-gates.log`、`qml-lint-only.log`）、目标契约用例通过（`contract-help.log`，9.91s）。过程中修掉两个真缺陷：① 首版平移符号反了（Right 反而把视野左移），新增用例当场抓住；② 用例自身两处错误（触界提示只在饱和按键出现、Shift 用了绝对坐标比较）。仍待：真实图片/DPI/焦点路径走查；擦拭/淡化浮层下 `primaryViewport` 不可见时退化为仅按 zoom 判定 |
| DS-01 | 已修复，待真机走查（P1） | 2026-11-25 修复：U12 规则抽为共享谓词 `FocusRing.js::keyboardFocusRing`（键盘理由+持焦者），7 个站点迁移（EdgeField 环原永不亮、两个 Button/ToolButton、两个裁剪字段、备注/样本 ID 字段、Inspector 暗色 tab 与 wipeSlider）；新增 `ui.focus_ring` 套件；192/192 全绿。**审计误报纠正**：任务标签 delegate 的 activeFocus 只能经 Tab 到达（MouseArea 不取焦点），本就诚实，未改。原缺口：焦点环触发机制不统一：约 10 处用 `activeFocus`（鼠标点击留环），可编辑 SpinBox（`ImageEditDialogs.qml:128`）的环按 Qt 6.11 行为永不亮；正确范式 `ReviewOffsetSpinBox.qml:28` `keyboardFocusRing`。下一步：逐控件移植+补 tst |
| DS-02 | 已修复，待真机走查（P1） | 2026-11-25 修复：IssueNoteDialog/SampleExportDialog 字段统一为全局 2px+Theme.focus（原 1px+accent）；wipeSlider 的 accent 边框经核实为把手常驻轮廓而非焦点色，保留（只修触发）。原缺口：焦点色/环宽三套标准：`IssueNoteDialog.qml:89`/`SampleExportDialog.qml:348` 用 `Theme.accent`+1px，`TabbedInspector.qml:734` 4/3/2.5 变宽，全局为 2px+`Theme.focus`。下一步：统一 |
| DS-09b | 已修复（P2） | 2026-11-26 修复：DS-09 的令牌收敛把 ToolbarCombo 的禁用文字从 `mutedText`（6.6:1）换成 `disabledText`，而 `disabledPanel` 是该色发布的最深表面，实测 4.39:1，低于 4.5 门禁——`ui.ToolbarCombo.Basic/Windows` 转红（对照组：暂存本次改动后在 HEAD 同样失败，确认为 DS-09 引入而非新代码）。`disabledText` 提升一档到 #94949a（menu 4.19 / window 5.40 / disabledPanel 4.75 / 与 mutedText 分层 1.6），并在 `tst_vcs_theme.qml` 增加 `disabledText on disabledPanel >= 4.5` 断言，把该表面的下限钉住（原先只钉 menu/window）。教训：**令牌收敛必须逐表面核对对比度，不能只核对原先那几个表面** |
| DS-03 | 进行中（批 1+2 完成，22/147 键） | 高对比跟随系统配色：已映射 22 键（背景 13 + 文本/线条 9），覆盖全部表面与分隔；`accent*`/`success*`/`warning*`/`error*`/来源识别色/`inverseText`/`disabledText` 刻意保留产品色（语义）。每批都有可失败用例与负向控制；**真机高对比端到端未验证**。 |
| CQ-01/02/03 | 待修复（P0，分批授权；2026-12-01 复核行数） | God 文件：`Main.qml` 6207 行（状态机在 QML JS）、`ImageWorkspace.qml` 6812 行。`Main.cpp` 已降到 922 行——约 2800 行证据 harness 早已在 `src/app/evidence/`，旧台账的 4354 行已过期。逐项抽离，保持 `--ui-*` flag/JSON 键/objectName/CTest 名不变 |
| BP-01/02 | 部分完成（2026-12-01 复核） | 选择器测试默认 2 个 CTest job（`build.ps1` 已实现）；sccache 0.19.0 已安装并写入 dev 的 `CMAKE_CXX_COMPILER_LAUNCHER`（实测有编译请求）。旧台账“未安装 / 478MB 死缓存”已过期。剩余：全套 1050-1420s 的时长本身，与 `RUN_SERIAL` UI 用例的取舍 |

### 2026-11-26 第二轮只读审计

三路只读审计（视频交互 / 图片交互与 God 文件拆分 / 构建与验证流程）新增 12 条视频发现
（VP-A…VP-L）、6 条图片 P2 与 7 项流程提案。分批复核与实施见
[ux-polish-2026-11-26](../plans/ux-polish-2026-11-26.md)；审计全文在
`out/verification/2026-11-26-audit/`（video/image/process 三份报告，每条带 file:line）。

| ID | 状态 | 问题、下一步与退出依据 |
|---|---|---|
| VP-A | 已修复，待真机走查（P1） | 2026-11-26 修复：非紧凑档走带三列在窄画布放不下时，右列（长按倍率+连续策略）固定贴右边、按钮行退到左列之后，两者在 646 px 宽度上同行重叠 244 px（反例实测：右列 366–646，按钮行 154–610），`next/next-five/next-second/last` 被覆盖、点击被吞。修法：把紧凑档的折行规则下放到非紧凑档——`wrapsColumns` 按三列 `implicitWidth` 判定，折行后按钮行只用左列钳制，层高增加一行。测试 `ui.player_osc::test_narrow_transport_never_stacks_its_columns` 钉住 646 px 必折行、1200 px 必单行；`ui.player_osc` 全绿、QML format/lint 通过（`out/verification/2026-11-26-vpa/`）。仍待：真实窗口/DPI 走查折行后的观感与走带高度变化 |
| VP-B…VP-L | 部分修复（P1/P2） | 按 [计划](../plans/ux-polish-2026-11-26.md) 批次 1 逐条实施。**VP-C 已修（2026-11-26）**：`WipeHandle` 在悬停/拖动/键盘聚焦时显示实时百分比徽章（视频与图片共用），交互结束隐藏，两个轴向都钉住。**VP-D 已修**：滚轮 seek 累积待定目标（反例 49,49,49 → 49,48,47）。**VP-F 已修**：时间线键盘焦点环。**VP-G 已修（2026-11-30）**：沉浸播放提示随本轮采样更新，首次呈现前显示“本次播放尚未测量”，取得样本后显示实际倍率和播放器跳过的完整帧组数。提示在窄画布换行，唤出走带时避让控件。主窗交互和真实窗口渲染均有回归用例。**VP-E 部分完成**：F11 语义刻意不变，帮助表 F11 行已提示"再按 H 隐藏控件（干净全屏）"。不在此表重复登记每条细节 |
| IMG-P2-a…f | 大部分修复（P2） | **a 已修**：`ModeChip` 激活后焦点交还工作区（反例：移除后 `activeFocus` 断言失败）。**c 已修**：帮助表补 `W`/`Alt+方向键`/`Enter / Esc` 并由契约用例钉住。**d 已修**：裁剪应用/取消可 Tab 到达、有角色/名称/键盘激活与焦点环；修复前 Return 落在"取消"上会冒泡触发应用（反例三条用例各自失败）。**f 已修**：宽档错误文字有全文 tooltip。**e 已修**：画布光标按工具族反馈（瞄准工具十字线、文字 I-beam、选择中性箭头、放大张开手掌）。**b 已修**：`Ctrl+=`/`Ctrl+-`/`Ctrl+0` 键盘缩放，编辑会话期间关闭。图片 P2 六条全部处理完毕（a/c/d/e/f/b）；审计未发现图片 P0/P1，一条 B 半幅写入 A 的 P1 假设已被源码复核否决 |
| BP-12…BP-18 | 部分修复（流程） | 流程报告：无改动构建仍约 7s/次重编重链、头依赖门禁每次 2 次、ctest 发现 2–2.5s、MainQmlContractTests 172 个 `RUN_SERIAL` 用例占切片 93% 等。**BP-12 已修**：根因是陈旧 MSVC 依赖记录（sccache 命中不重放 `/showIncludes`，头文件搬家后记录指向已删路径），普通构建每次重编 15 对象/重链 14 EXE/重生成 qmltypes（9.35s）；一次 `SCCACHE_RECACHE=1` 构建修复后 **2.50s、仅 1 个 glob 步**，`quality.msvc_dependencies` 现在会诊断并给出修复命令（契约用例 9/9）。**BP-13 已修**：头依赖门禁每次调用从 2 次降为 1 次（约 0.74s/次），`lint-changed` 内部重复依赖移除。**G3 已落地**：`quality.qml-resources` 双向核对 QML 源树与模块 qrc（54 文件/65 条目，自计数），未登记文件与悬空条目都会失败；负例探针验证。其余提案与守卫（门禁逐条退出码、vcpkg 基线、`NOMINMAX`）见计划批次 3 |

### 2026-11-01 复核记录

复核基线：目录重组提交 `315ac65` 之前的 `c0dba16` 工作树，加上当天新增的测试与文档。方法为只读
源码核对（两名独立 agent 分工：仓库/打包结构审计与缺陷审查），未取得运行期硬件证据。

- **迁移可核对**：77 个删除/新增对按 blob 哈希逐一比对为逐字节迁移；25 个 CMakeLists 的 177 条
  `src/`/`include/` 路径全部存在，`src/*/src` 下无未被任何目标引用的 `.cpp`；迁移后的子目录都已进入
  对应测试目标的 include 目录。
- **打包链一致并且实跑过**：`Install.cmake`/`VerifyPackageStage.cmake` 引用的安装期文件、必需载荷、
  版本派生名（`CompareStationShell-2.7.dll`、`CompareStation-2.7.0-windows-x64`）与 2.7.0 一致。
  2026-11-01 本地顺序执行 release 增量构建 → `cpack --preset release-zip` → `verify-release-package.ps1`：
  CPack 前的 staging 门通过，产物 `CompareStation-2.7.0-windows-x64.zip` 27.1 MiB，包自校验 16 项
  全部 PASS。这证明打包管线在整理后仍可用，但**不是**发布门禁：硬件/性能门禁、干净机解压与真实
  注册表行为都没有在本轮验证。
- **仍未关闭**：ENG-01、ENG-02、PERF-01、PERF-03 与上一节新增的 ENG-04、ACK-01。它们的共同点是需要
  反例测试（邮箱换代、失败原因通道、critical 队列满队、ACK 重武装），本轮没有硬件的运行期证据，不按
  「已修」上报。
- **DPI-01**：源码修复与纯函数用例已落地，实机自然启动与 100–200% 缩放仍未验证。

2026-10-28 性能批次工作区实现（行为测试已过，实机硬件门禁待验，见 V-01/D-011）：节奏
定时器改高分辨率等待定时器；播放遥测拆独立 `playbackTelemetryChanged`（约 4 Hz 节流、
异常态即时）并按输入身份缓存投影集合（markers/媒体信息/兼容性），消除播放期每帧
`stateChanged` 全量扇出；多源解码器并行开箱、每 actor 只做一次源身份验证；PTS 索引落盘
（含回读校验）移出探测关键路径；D3D11VA 零拷贝 y/uv SRV 随解码表面资源缓存；对齐分析
worker 降 BELOW_NORMAL；软解 sws 色彩配置按需重设；悬停缩略图缓存改插入序逐出、播放中
跳过无效 grab。测试入口：`SteadyDeadlineSchedulerTests`（新增亚量子精度用例）、
`ReviewControllerTests`（遥测拆分/缓存重建）、`tst_timeline_thumbnail_cache.qml`。暖缓存
启动 A/B（同机交替、GameViewer 虚拟显示会话）：空载 810→790ms、单源 803→780ms、双源
首帧组 1240→1200ms（median）；物理屏硬件门禁未跑，虚拟桌面数字不作为发布证据。

2026-10-27 体验改进的工作区实现还包括：返回查看保留编辑会话与撤销历史；未保存的后台任务和窗口退出提供按任务命名的保存/放弃入口；图片/视频标签补键盘、可访问名称和活动项滚入视野；原大按钮明确为「原大 100%」。新截图与样式/DPI 测试来自测试宿主，不作为 DPI-01 的自然启动或真实读屏验收。详见同一[实施方案](../plans/ux-continuity-2026-10-27.md)。

### DPI-01 取证更正

10-24 的“应用继承父进程 DPI 感知性、DPR=1、提高 z 即可修复”解释已被 10-25 的记录修正：
应用实测为 per-monitor DPI 感知，系统缩放 100% 与 EDID 推导 DPR≈1.77 可以同时出现。
该机器不同启动路径都观察到底部裁切，旧 z=500 实验未能复现。当前只保留裁切现象和
默认窗口未按屏幕约束的源码事实，不把绘制顺序当作已确认根因。

历史截图在 `out/verification/ui-design-2026-10-24/baseline/`，更正记录在清理前提交
`4ca3abb` 的本文件中。复验要记录父进程、应用实际 DPI 感知性、Qt DPR、客户区物理尺寸、
可用屏幕几何与自然启动结果；强制调整窗口后截图不能代替自然启动验收。

## 已实现但仍有验证缺口

| ID / 范围 | 已有行为与待验边界 | 入口 |
|---|---|---|
| V-01 / V-02 / D01 | 播放状态、两种连续性策略、完整帧组、呈现 ACK 已有；负载统计和最新候选的真实 D3D11VA 长播仍需验证。呈现 ACK 间隙、调度跳过与源重复标记不能相加，也不等于物理屏幕漏刷 | `PlaybackCoordinator`、`RenderAckRelay`、`PlaybackEvidenceCollector`；[trace](trace-schema.md)、[runner](../self-hosted-runner.md) |
| V-03 | 索引/时间/人工锚点和 PTS 精确性已有；30/60 fps、VFR、非零起始、偏移与缺帧真实素材仍需端到端核对，换 GT 不得改变时间线或区间 | [对齐契约](../alignment.md)、`ComparisonExactnessTests`、`MultiSourceFrameProviderTests` |
| V-05 / I-02 / COLOR5 | 视频规范化平面、图片 RGBA8/转换后 RGBA16 与 ICC 显示转换已有；源平面保真、完整高位深和 Windows 输出/跨屏/物理颜色不能据此宣称已验证 | [媒体支持](../media-support.md)、[颜色契约](image-color-contract.md)、[颜色样本](image-color-samples.md) |
| V-07 | MAE/PSNR、当前帧优先窗口、阈值/策略缓存复用、泳道已接线；真实素材性能与数值口径走查待验。指标使用转换后全帧 RGBA8 RGB，不受视口 ROI/显示增益影响 | [窗口性能](pair-metrics-window-performance.md)、[阈值复用](pair-metrics-threshold-reuse.md)、[ADR 0005](../adr/0005-pixel-difference-metrics.md) |
| V01 / V02 / V03（路线） | 同 ROI 局部窗、全画布直看、双参考差异均已有；D3D11VA、DPR、旋转/SAR、三源持续切对仍待实机走查。盲比随机顺序等扩展未做 | `ComparisonSurface`、`D3d11ComparisonRenderer`、`MainQmlContractTests` |
| TASK-01 / D-022 / D-024 | 图片/视频任务标签已随 `9640b52` 合入，`377cb2a` 补同名消歧。待验视频切回时延/稳定性、后台任务资源、倍率恢复和标签窄窗/DPI。图片仍只有一个编辑会话，跨重启恢复明确不做；批量多开、关闭其他/全部不属于现有能力 | [视频标签契约](../plans/video-task-tabs-design.md)、`ImageTaskHostTests`、`VideoTaskHostTests`、`MainQmlContractTests` |
| FLOW1 / FLOW2 / E01 / E03 | 图片记录恢复、来源/观察信息交接和精确样本 UI 已接通；真实素材的打开→记录→重开→恢复→导出独立读回仍需当前候选证据；便携问题包与批处理是后续扩展 | `IssueLogController`、`SampleExportController`、`SampleExportWriter`；[记录方法](reproducible-baseline.md) |
| UX-13 / D-020 | 窄窗重排已实现；2026-10-28 工作区改动按可用宽度恢复图片打开／差异入口，并避免视频时间码与播放按钮重叠，具体验证见[工作区布局](../plans/ui-workspace-redesign-2026-10-24.md#13-2026-10-28-显示与交互精修)。详情浮层临时遮挡、紧凑状态点辨识与少量 fontMicro 可读性仍待用户复核。旧 ≤120 px 走带目标未达（10-22 为139），不能自动放宽为139；单/双源 compact 添加按钮边界仍待补 | [窄窗约定](../plans/ux13-narrow-window-redesign.md)、[工作区布局](../plans/ui-workspace-redesign-2026-10-24.md) |
| A4b / S-01 / S-02 | 二次启动 PID 握手和前台授权已有；Explorer 双击唤起、旧安装路径迁移与用户机器重复菜单需真实桌面复验。测试进程缺前台授权时的结果不能证明产品成功或失败 | `StartupRequestBroker`、`FileAssociationRegistration`、shell smoke |
| RELEASE | 干净 Windows 解压包、应用本地运行库、物理显示、D3D11VA 长播及适用覆盖率等门禁需绑定具体发布候选；过去的例外不会自动豁免新版本 | [发布记录](../releases/)、[打包政策](../building.md#zip-只打包必要运行时)、[真实走查](real-environment-verification.md) |

## 已解决或已有能力索引

- **图片分割比较与视频操作反馈（2026-11-28）**　分割画面两侧的 A/B 标牌按文件名和各自分区宽度收紧，上下分割时分别停在对应区域。切到图片工作区会清除上一个视频的区间或比较操作提示，共用消息继续显示。回归用例见 `ui.ImageWorkspaceManual` 和 `VideoRangeFeedbackExpiresOnWorkspaceSwitchButSharedMessagesSurvive`。
- **小窗口视频审查（2026-11-28）**　800×480 逻辑像素下，文件栏改用抽屉，关闭时画布宽 772，原先停靠时仅 518。打开抽屉可选择文件、查看历史或返回画布，遮罩覆盖底部播放控件。960×640 下文件栏继续以 232 像素停靠。窄窗与停靠边界由 `FileSidebarKeepsFixedWidthAndYieldsToTheCanvasGuard` 验证。
- **欢迎页与播放控件（2026-11-28）**　640×300 的欢迎区完整显示四个入口；标签无法横排时按列放置，焦点跟随滚动。真实视频窗口已复拍中央播放及两侧八个导航图标，`ui.vcs_tool_button_icon` 检查播放、暂停和禁用态的实际像素。前后证据保存在 `out/verification/20261128-ui-proportions/`。

- **UX-JOG-03（2026-11-28）**：长按左键倒退，中途按住 Shift 再松左键，现在会停止走带。
  切换快捷键预设后松开逗号键，也按它按下时的方向结束。输入框和列表可继续处理它们收到的长按重复事件。
  Windows 上按 Qt 插件发送松手事件时使用的虚拟键识别长按，覆盖按下后受 Shift 影响的标点键，
  以及主键区与小键盘发送相同虚拟键、平台只送达一次松手的情况。
  Release 的 Qt 事件、走带状态机和控制器回归通过 43/43。旧实现漏掉 Shift 松手，
  中间实现按扫描码跟踪时漏掉共享虚拟键的松手，两组反例分别在修复前复现。

以下保留旧 ID 以免重复开工。“已实现”不覆盖上一节列出的人工/性能验证缺口。
逐轮命令和测试数字可在 Git 历史读取，不能用旧数字认证当前构建。

| ID | 当前状态与证据入口 |
|---|---|
| V-04 / MEDIA1 / MEDIA2 | 支持范围已写入 README/媒体支持；AV1/VP9 当前不扩展（D-007），不是等待无条件实施的缺陷 |
| V-06 | `PreviewThumbnailService` 已为未播放帧独立解码；无结果降级时间码，近似缓存不冒充精确帧。多源预览条带尚未实现 |
| I-01 / I-05 | Alpha/背景/通道、独立 Alpha 差异与统一 RGB MAE 已有；增益只改差异显示，不改统计。`ImagePairLoader::analyzeDifference/renderDifference` |
| I-03 | PNM 家族入口及格式样本已具备，实际支持边界以 [媒体支持](../media-support.md) 为准 |
| I-04 | 图片真实尺寸与视频物理像素尺度已有；[视口像素尺度](viewport-pixel-scale.md)保留回读方法与证据 |
| I-06 | 单像素取样与差值场/渲染缓存已有；≤2K 使用基线不等于 8K 专项验收 |
| C-01 | 图片不做三图（D-005）；视频三源、GT 与比较对分离已实现 |
| C-02 / F01 / D02 | 图片单图 A/B 与淡化、插帧协议导入/生成帧导航、附近帧诊断卡已有；不按奇偶猜生成帧，真实素材审查待验 |
| U-01 / U-02 / U-03 | 打开入口、对调/单侧替换、控制条 hover 保持均已接线；`MainQmlContractTests`、`ImageReviewControllerTests`、`tst_player_osc.qml` |
| V-08 / FLOW3 / C1 | 文件夹/共享最近历史、单图目录翻页、单视频续播已有；[文件夹契约](video-folder-browser.md) |
| V-09 / V-10 | 时间线身份色与窄窗 OSC 遮挡已有修复；[标记图例](timeline-marker-legend.md)与主窗契约 |
| P1-A / P1-C / P1-D / P2-A / P2-B（10-05 审查） | 导出时间原点、阈值高亮背景、事务发布、VFR 导出入口和坏点占比已修；`ClipExportWriterTests`、`ClipExportControllerTests`、`ComparisonSurfaceTests`，相关 clip-export 专题保留 |
| P1-B / P2-C / P2-D（10-05 审查） | 指标/显示口径和 ACK 边界已有说明；图片 ICC 已实现，物理显示和视频完整色管仍见 COLOR5/V-05 |
| UX-01–12 / UX-14–20 / EX-03–04 / EX-06–08 | 相关菜单/键盘/文案、模式入口、令牌与导出反馈已实现；UX-15 手柄键盘路径、UX-17 字号令牌均已收口，UX-19 交付选择保留 D-019 |
| E-01 / E01 / E02 | 构建依赖修复、启动测量/首帧前 splash、诊断可关闭已有。构建环境以 [构建指南](../building.md) 为准；[启动专题](startup-performance-v2.md)只证明其标注版本。**2026-11-03 启动优化轮**：基线重绑 `bb9ae4f`（spawn→窗口 477.3 / exec 791.0 / 带文件首帧 866.1 ms），C4-a 设备 worker 预创建+show 前注入落地保留（sg-init −169~−177 ms、exec −164~−203、首帧 −171~−203，release 全量 1554/1554）；qmlcachegen（字节码被消费但 QML 段成本是每引擎类型构建，省 ~0）与 Controls 风格链预热（净 +4~8 ms）已回退；懒加载候选遇交互回归受阻未落地。详见启动专题 Step 11 与 [设计文档](../plans/startup-optimization-2026-11.md) |
| 五工作区布局 | `9640b52` 合入，`377cb2a` 收敛背景选择器/同名标签，`d3ce2a9` 收敛图片来源 pill；弹窗轻阴影仍为推迟项，DPI-01 未修复 |

## 2026-12-01 交互归属与视觉一致性修复（已修）

两路只读审计（键盘/指针交互、视觉一致性）按 `file:line` 取证后，组织者逐条复核源码并修复。
每项都有可失败用例；负向控制为临时撤回修复后用例转红、还原后重新通过。

| ID | 状态 | 修复与证据 |
|---|---|---|
| VP-H2 | 已修 | 帧跳转字段打开后未声明 `textEditingInputContext`，Main 的输入路由把它当普通画布焦点：输入帧号时数字键切换视图模式、方向键被走带过滤器吞掉。字段容器声明该标记，`Ctrl+G` 同时受 `inputContext` 门控（字段打开时仍可再按一次关闭）。用例 `ui.MainQmlContractTests.FrameJumpFieldOwnsTheKeyboardWhileItIsOpen`：画布持焦时 `Ctrl+G` 打开字段 → `inputContext` 为 1、媒体快捷键关闭、键入 `2` 只进字段不改模式；关闭后同一按键重新切换模式（正控）。负向控制：标记恒 false 时在 `inputContext` 断言转红。 |
| UX-15b | 已修 | 分割线手柄聚焦时方向键被窗口级 `JogKeyHandler` 先消费，手柄无障碍描述承诺的 1%/5% 移动永远不发生。手柄声明 `blocksJogKeys`，Main 新增焦点遍历 `focusBlocksJogKeys`，`ReviewShortcuts` 在阻塞时停用 jog 并取消按窗。用例 `ui.MainQmlContractTests.FocusedSplitHandleOwnsTheStepKeys`（手柄聚焦 → `jogKeysBlocked` 为 true、handler 停用；交还焦点恢复）。负向控制：移除标记后 `jogKeysBlocked` 断言转红。 |
| VP-01b | 已修 | 时间线拖动在条外松手时 `onExited` 因按住被跳过、`onReleased` 不清 `hoverFrame`，悬停引导线与 260 ms 缩略图预览钉在旧帧盖住画面。释放/取消且指针不在条内时清除。用例 `ui.timeline_tracks::test_scrub_released_outside_the_bar_clears_the_hover_preview`；负向控制撤回清除后转红。 |
| IMG-P2-g | 已修 | 图片工作区首次激活后常驻，其 `Ctrl+=/-/0` 只按控制器门控，切回视频后与视频侧同一和弦同时启用（重置可能落到隐藏视图）。三个和弦加 `workspace.visible` 门控。用例 `ui.ImageWorkspaceManual::test_zoom_chords_are_disabled_while_the_workspace_is_hidden`（`finally` 恢复可见性，失败不污染后续用例）；负向控制移除可见性门控后转红。 |
| DS-01b | 已修 | 裁剪宽度字段用键盘专用焦点环，高度字段仍用 `activeFocus`：鼠标点击高度字段也会亮键盘环。改走同一个 `FocusRing.keyboardFocusRing`。用例 `ui.ImageWorkspaceManual::test_crop_size_fields_share_the_keyboard_only_ring`（两字段各自验证指针 1 px / 键盘 2 px）；负向控制还原 `activeFocus` 后指针断言转红。 |
| DS-07b | 已修 | 7 处 `Behavior` 直接用 `Theme.animationFast/Base`，未走 `Motion.duration()`，系统关闭动画时仍播放：`ReviewActionButton`（2）、`TimelineTracks`（3，新增 Motion 实例）、`VcsMenuBar`、`VcsScrollBar`。全部改走 `motion.duration`；时间线的 OutQuad 曲线按原注释保留。 |
| DS-09b | 已修 | 任务标签来源数徽章的 `mutedText` 落在半透明 hover 面上（合成后约 3.8–4.5:1，低于 4.5）。改为 `secondaryText`（该面上 ≥5.4:1）。 |
| IMG-P2-h | 已修 | 检查器 B 侧路径文本省略后没有 tooltip，A 侧有；补同款 `HoverHandler` + `VcsToolTip`。 |
| IMG-P2-i | 已修 | 裁剪“取消/应用”两键水平内边距 16/18 不一致，统一为 `Theme.spaceSection`（16）。 |

**仍未处理（下轮候选，均有 `file:line`）**：

- `TabbedInspector.qml` 的 32 px 与 `EmptyReviewView.qml` 的 32 px 经复核不是命中区下限
  （前者是标签行高、后者是应用标记图形），刻意不改成 `hitAreaMinimum`。
- 空格归属、画布右键菜单与平移光标、阶段覆盖层圆角与组合弹窗行动效已分别在同日的
  第二批、第五批、第六批修复，见下节。

**验收（`1e3ba7c`）**：`ui.MainQmlContractTests` + `ui.WipeHandle.*` 串行 199/199；
`ui.ImageWorkspaceManual`、`ui.timeline_tracks`、`ui.player_osc` 通过；C++ `format-check`
（477 文件）与 QML `dvs_format_check_qml` / `dvs_lint_qml` 通过；`lint-changed` 报 0 个
可 lint 的 C++ 改动（本次只改测试与 QML）。未做真实窗口/读屏器/DPI 走查。

**流程教训**：验证 ctest 时不要把输出接 `Select-Object -First N` —— 管道提前结束会杀死
wrapper 却留下 ctest 继续跑并占住 preset 锁，后续命令报“另一个构建正在使用”；改为整份
重定向到日志文件、再读尾部与 `Testing/Temporary/LastTest.log`。

### 图片工作区：观察位置与指针契约（2026-12-01 第二批，已修）

图片工作区只读交互审计（`ImageWorkspace.qml` / `ImageViewport.qml` / `ImageReviewController.cpp`）
确认后修复；每项均以临时撤回修复的负向控制验证用例转红。

| ID | 状态 | 修复与证据 |
|---|---|---|
| IMG-08b | 已修 | `imageMagnified` 只看 `zoom > 1.001`：原大 100%（zoom = 1.0）的大图已经超出视口，方向键却落到目录翻页，按一次就跳到相邻图片。改为按实际绘制尺寸与视口比较（fit 由尺寸判定，不再由倍率推断）；开掌光标与 PageUp/PageDown 的 magnified 语义随之正确。用例 `test_true_size_picture_pans_before_stepping_the_directory`（1920×1080 在 960 宽舞台下）；负向控制还原后该用例在 `imageMagnified` 断言转红。 |
| IMG-VIEW-01 | 已修 | 单图打开/目录翻页无条件 `resetView()`：放大观察缺陷后按“下一张”回到适应窗口。成对切换与单侧替换早已按 `retainsObservationPosition` 保留。同步与异步两条主图提交路径改为同一规则，首张仍从默认开始。用例 `ui.ImageReviewControllerTests.OpeningTheNextSingleImageKeepsTheObservationPosition`；负向控制还原无条件 reset 后转红。 |
| IMG-KEY-01 | 已修 | 编辑态隐藏比较视图与模式行，但 `A`/`O`/`P` 仍改通道视图与探针口径，用户返回查看才发现状态被改。三键在编辑态停用，离开编辑恢复。用例 `test_channel_view_keys_are_inert_while_editing`；负向控制移除门控后转红。 |
| VP-CTX-01 | 已修 | 视频画布右键菜单在按下即弹出（Windows 惯例为松开），右拖也会弹。改为松开且位移 < 4 px 才打开。用例 `ui.MainQmlContractTests.ViewerContextMenuOpensOnReleaseNotOnPress`；负向控制还原按下弹出后转红。 |
| VP-CUR-01 | 已修 | 放大后的视频画布可左拖平移，但光标始终是箭头；图片视口早已用开掌/抓取手。按 `viewScale > 1`（fit = 1.0）切换开掌/抓取。用例 `ui.MainQmlContractTests.ZoomedCanvasShowsTheGrabCursorBeforeAndDuringPan`；负向控制还原箭头后转红。 |

**验收（第二批）**：`ui.MainQmlContractTests` 串行 **197/197**；`ui.ImageWorkspaceManual`
通过（含两条新用例）；`ui.ImageReviewControllerTests` **68/68**（1 项既有跳过）；五处
负向控制分别转红后还原。QML format/lint 通过，`lint-changed` 1/1 clean；C++ format-check
在 `format` 后复检通过。未做真实窗口/读屏器走查。

### 淡化（fade）键盘路径（2026-12-01 第三批，已修）

淡化模式此前没有任何键盘路径：三个吸附 chip 是裸 `Rectangle` + `MouseArea`，滑杆不在 Tab 链，
键盘用户能进入模式却无法调整混合比例。

| 修复 | 证据 |
|---|---|
| 三个吸附点收口为内联组件 `FadeSnapChip`：Tab 停靠点、Space/Return/键盘回车激活、`Accessible.Button` 名称、仅键盘焦点时的 2 px `Theme.focus` 环；端点只在精确 0/1 时点亮，中点保留 0.1% 容差（与旧行为一致）。 | 用例 `test_fade_controls_are_keyboard_reachable_and_adjust_the_blend`；负向控制把 `activeFocusOnTab` 置 false 后该用例在“滑杆必须是 Tab 停靠点”断言转红。 |
| 滑杆进入 Tab 链，`stepSize 0.05`（与滚轮同一步长），箭头 ±5%、PageUp/PageDown ±50%，`Accessible.Slider` 名称与 A/B 百分比描述，键盘焦点时手柄 2 px 环。 | 同一用例：右箭头把 0.5 调到 0.55；Space/Return/键盘回车分别落到 0/1/0.5；未聚焦 chip 保持 1 px 中性边框。 |

**验收（第三批）**：`ui.ImageWorkspaceManual` 通过（84 条函数）；受影响的
`ui.MainQmlContractTests.*Image/Fade/Wipe` 子集通过；QML format/lint 通过。裸 `Item` 没有
`visualFocus`/可跟踪的 `focusReason`，chip 的环因此按 `FocusRing.js` 注释里的“指针区从不取焦”
例外使用 `activeFocus`。

### 文件夹配对侧栏键盘路径（2026-12-01 第四批，已修）

配对侧栏此前只有指针路径：行不可聚焦、没有 Enter 打开、没有 `Accessible` 角色，键盘用户
无法完成一次文件夹走查。

| 修复 | 证据 |
|---|---|
| 列表成为 Tab 停靠点（`keyNavigationEnabled: false` 防止视图改写 `currentIndex`，`Accessible.List`），自带键盘游标 `navigationRow`，与画布已提交的 `currentRow` 分离：上下/Home/End 移动、Return/键盘回车/Space 打开、Escape 清除；游标行画 2 px `Theme.focus` 环。 | 用例 `test_folder_pair_sidebar_is_keyboard_reachable_and_opens_rows`（真实 `ImageFolderPairModel` + 两个临时文件夹、4 行）；负向控制把 `activeFocusOnTab` 置 false 后该用例在“列表必须是 Tab 停靠点”断言转红。 |
| 完整行走 `openPairAt` 的已提交协议（Return 后 `currentRow` 前进、`pairSelected` 一次）；单侧行走异步 `openSingleSideAt`（pending → 终态），Escape 不改变已提交选择。 | 同一用例：Return 打开第 0 行、`pendingPair` 3 后终态 `currentRow` 3；行委托带 `Accessible.ListItem`、名称与 `selected`。 |

**验收（第四批）**：`ui.ImageWorkspaceManual` 通过（86 条函数）；受影响的
`ui.MainQmlContractTests.*Image/Folder/Fade/Wipe` 子集通过（55 项）；QML format/lint 与
C++ format-check 通过，`lint-changed` 覆盖新增的测试宿主代码。

**图片工作区审计已清空**：淡化键盘路径与配对侧栏键盘路径都已修复，`file:line` 候选清单
不再有未处理项；后续候选回到第一批的全局清单（Space 双重归属、阶段覆盖层圆角尺度、
组合弹窗行动效等）。

### 空格归属：全局播放/暂停（2026-12-01 第五批，已修）

第一批留下的“空格键双重归属”是唯一未实测的交互问题。两条合同用例实测出结果：聚焦走带 chip
时，Space 被 chip 自身消费，全局播放/暂停不触发；换成“更多”chip 后结果相反（走带展开、没有
任何播放命令）。Space 的含义随焦点漂移，与帮助表“空格 = 播放/暂停”不一致。

| 修复 | 证据 |
|---|---|
| 走带 chip（`RangeChip`）：Space 不再激活 chip，而是转发全局播放/暂停；Enter/Return 激活 chip。图标按钮（`TransportButton`）移出 Tab 链：按钮默认用 Space 按下，聚焦时会吞掉全局键；它们的动作都有全局和弦（←/→/Home/End）与指针路径。 | `SpaceStaysTheGlobalVerbWhileATransportChipHasFocus`：聚焦“更多”chip，Space 后 `transportExpanded` 不变且恰好一条 `PlayCommand`；Return 才展开。`FocusedPlaybackChipTogglesPlaybackExactlyOnce`：聚焦播放按钮，Space 只提交一条命令（不会 Play→Pause 互相抵消）。 |
| 负向控制：还原 chip 的 Space 激活后，第二条用例在“Space 不得激活聚焦 chip”断言转红（展开发生、无播放命令）。 | `out/verification/20261201-input-ownership/round5-space2.log`（还原态）；修复后两条用例通过。 |

**验收（第五批）**：`ui.MainQmlContractTests` 全量串行 **199/199**；QML format/lint 与
C++ format-check 通过；`lint-changed` 覆盖测试宿主改动。控制台连续性单选等表单控件仍保留
Space 的表单语义（焦点在表单控件内时由控件消费），这是有意的例外。

### 视觉尺度与弹窗动效（2026-12-01 第六批，已修）

| 修复 | 证据 |
|---|---|
| 阶段覆盖层 7 处字面量 `radius: 5` 落到主题尺度：6 个悬浮玻璃板/横幅改用 `Theme.radiusSubtle`（6），26 px 来源色块改用 `Theme.radiusMicro`（4）。 | 合同用例 `StageOverlayCornersStayOnTheThemeScale` 逐个读取 `analysisControlsChrome`、`pixelScaleBadgeBackground`、`viewportPixelReadoutPlate`、`differencePeekIndicator`、`inexactDifferenceBanner`、`candidateDifferenceBanner` 的 radius 并断言属于 {4,6,8,10,12,18}；负向控制把一处改回 5 后报 `analysisControlsChrome radius=5`。来源色块是 Repeater 委托（harness 不铺舞台面板），由令牌替换与 QML 门禁覆盖。 |
| 组合弹窗行高亮瞬变：`ToolbarCombo` 委托背景加 `Motion` + `Behavior on color`（与 `VcsMenuItem` 同曲线同时长）；原对比度用例改为 `tryCompare` 等待稳定色。 | `tst_toolbar_combo.qml` 新增 `test_row_highlight_fades_instead_of_jumping`：键盘移动高亮后第一帧仍为旧色、随后收敛到高亮色；Basic/Windows 两种样式都跑。负向控制移除 Behavior 后该用例转红。 |

**验收（第六批）**：`ui.MainQmlContractTests` 全量串行 **200/200**；`ui.ToolbarCombo.Basic/Windows`
通过；QML format/lint 与 C++ format-check 通过。

### CQ-01b 切片 2：淡化带抽离（2026-12-01 第七批）

| 修复 | 证据 |
|---|---|
| `ImageWorkspace.qml` 的淡化带（滚轮、三个吸附点、比例读数、滑杆与键盘契约）整体移入 `FadeBlendBand.qml`（183 行），工作区只保留可见性判断与锚点。新组件以 `required property var imageReview` 取控制器，`fraction` 只读属性成为读数/选中/滑杆的单一来源；对象名、可访问角色与键盘行为不变。 | `ui.ImageWorkspaceManual` 全量通过（含淡化键盘、端点探针、吸附点用例）；受影响的 `ui.MainQmlContractTests` 图像/擦拭子集 13/13；QML format/lint 通过。 |

**教训**：新 QML 文件必须登记进 `dvs_ui_qml_resources.qrc`——产品与契约套件从 `qrc:/qml` 加载，
只有 QML 测试从源码目录加载；漏登记时 QML 测试全绿而契约套件报 “FadeBlendBand is not a type”。

**顺带校正台账（复核后）**：`Main.cpp` 已不是 4354 行（现 922 行，证据 harness 在
`src/app/evidence/`）；`ImageWorkspace.qml` 现 6812 行；sccache 已安装并写入 dev 的
`CMAKE_CXX_COMPILER_LAUNCHER`（实测有编译请求），选择器测试默认 2 个 job 也已生效。

### CQ-01b 切片 3：检查器页签与状态徽标抽离（2026-12-01 第八批）

| 修复 | 证据 |
|---|---|
| `InspectorTabButton`（69 行，零 `control` 引用）与 `StatusBadge`（93 行，原 3 处 `control.compactChrome`）移出 `ImageWorkspace.qml`；`StatusBadge` 以显式 `compactChrome` 属性接住紧凑档，7 个实例各传 `control.compactChrome`。 | `ui.ImageWorkspaceManual` 全量通过；受影响的 `ui.MainQmlContractTests` 图像/擦拭子集 12/12；QML format/lint 通过。 |

**选择依据**：按 `control.` 引用数挑选可搬动的组件——`InspectorTabButton` 0 次、`StatusBadge` 3 次；
`WipePane`（233 次）需要先收敛属性面，暂不搬，避免把“上帝属性”从文件搬进组件。
`ImageWorkspace.qml` 由 6812 行降到 6674 行。

### CQ-01b 切片 4：编辑工具栏按钮抽离（2026-12-01 第九批）

| 修复 | 证据 |
|---|---|
| `EditRailButton`（64 行）移入独立文件；组件体只用到自身属性与 `Theme`，实例区仍留在工作区。`ImageWorkspace.qml` 由 6674 行降到 6619 行。 | `ui.ImageWorkspaceManual` 全量通过；受影响的 `ui.MainQmlContractTests` 图像/擦拭子集 12/12；QML format/lint 通过。 |

**更正**：上一批把“`EditRailButton` 79 次引用”当成组件体耦合，实际统计区间包含实例区；组件体是 0 次。
教训：按行号区间统计耦合前，先确认组件体的结束位置，否则会把实例的属性绑定误判成组件的依赖。

### CQ-01b 切片 5：探针十字线抽离（2026-12-01 第十二批）

| 修复 | 证据 |
|---|---|
| `OverlayCrosshair`（133 行）移入独立文件，组件不再反向读 `control`：悬停点、详细模式、取样函数、卡片标签函数与通道格式化都变成显式属性，两个实例（擦拭 `wipe`、淡化 `fade`）各自传入。`ImageWorkspace.qml` 总行数 7173 → 7066。 | `ui.ImageWorkspaceManual` 通过；受影响的 `ui.MainQmlContractTests` 探针/擦拭/淡化子集 12/12；QML format/lint 通过。 |

**行数口径更正**：此前台账里的 `ImageWorkspace.qml` 行数来自 `Measure-Object -Line`，它只数非空行；
文件真实行数应看 `(Get-Content).Count`（本批前 7173 行、非空 6619 行）。后续台账统一记总行数。

### CQ-01b 切片 6：A/B 身份芯片抽离（2026-12-01 第十三批）

| 修复 | 证据 |
|---|---|
| `ImageSourceChip`（224 行：徽标、文件名、直看点击、单侧关闭菜单、拖放替换面）移入独立文件。工作区传入 10 个显式属性（`hasPair/hasPrimary/hasSecondary/compareMode/singleViewShowSecondary/compactChrome/editModeActive/closeSideBlockedReason/isImageFileUrl/focusTarget`），关闭菜单后的焦点归还走 `focusTarget` 而不是 `control.forceActiveFocus()`。芯片仍用 `directLookRequested/replaceDropped/closeRequested` 三个信号表达意图，两个实例各自绑定，因此不会把一侧的关闭落到另一侧。`ImageWorkspace.qml` 总行数 7066 → 6884。 | `ui.ImageWorkspaceManual` 通过；受影响的图像/拖放/芯片合同用例 52/52；QML format/lint 通过。 |

### CQ-01b 切片 7：擦拭半屏抽离（2026-12-01 第十四批）

| 修复 | 证据 |
|---|---|
| `WipePane`（37 行）移入独立文件。它原本直接读父作用域的 `wipeOverlay` 几何（`drawX/drawY/drawWidth/drawHeight/width/height/visible`），所以改成 `required property Item overlayItem` 加 `imageReview/pixelGridEnabled/smoothSampling` 三个显式依赖；两个实例（A/B 半屏）各自传入。`ImageWorkspace.qml` 总行数 6884 → 6847。 | `ui.ImageWorkspaceManual` 通过；受影响的擦拭/图像/拖放/芯片合同用例 56/56；QML format/lint 通过。 |

**更正**：此前台账写 `WipePane` 组件体引用 `control` 233 次，实测组件体 37 行、只有 3 处 `control.*`
（另有 7 处父作用域 `wipeOverlay` 引用）。233 这个数字来自按行号区间统计时把实例区与相邻组件一起算进去。
教训同前：先确认组件体边界，再统计耦合。

> 矮窗口/弹层/菜单类改动先过 [矮窗口审计清单](short-window-audit.md)；它把第十、十一、十七批的结论
> 与测量纪律集中成一份可复用的检查表。

### 帮助标题固定（2026-12-01 第十七批，已改）

第十批把表格放进滚动容器后，标题行（“键盘快捷键 / Esc 关闭”和预设副标题）也跟着滚动：向下翻到最后几行时
看不到关闭提示。现在标题行与副标题留在滚动区外，只有条目滚动，行高由“overlay 高度 − 标题 − 内边距”计算。

| 修复 | 证据 |
|---|---|
| `ShortcutHelpOverlay` 的 `Component` 根从 `Flickable` 改为 `Column`：标题/副标题固定，`Flickable` 只包住 `GridLayout`；`implicitHeight` 用 overlay 高度减去固定头部，弹窗原有的高度封顶继续生效。 | 合同用例新增断言：滚动到 `End` 后 `shortcutHelpTitle` 的 scene y 不变（差 < 0.5 px），`contentY` 到底；`ShortcutHelpFitsAndScrollsOnAShortWindow`、两个帮助模型用例 3/3 通过。 |

> 键盘与焦点规则集中记录在 [键盘与焦点契约](keyboard-contract.md)；改共享输入行为前先读它，
> 并按文末要求跑 `-TestGroup Ui`。

**分组验证（第六十至六十九批）**：在 `bd7f677` 上按组跑完整验收路径，**全部 8 组全绿**——
`Ui` 747/747、`Playback` 443/443、`Media` 405/405、`Core` 312/312、`Images` 232/232、
`Shell` 87/87、`Sidebar` 52/52、`Build` 20/20（含 architecture/e2e/quality 标签；Ui 组 4 个
环境相关用例按设计 skip）。合计约 2298 项，这是本会话第一次按组覆盖全部验收路径，而不是只跑
`ui.MainQmlContractTests`。

**全仓 Space 审计（第五十四批）**：grep 全部 `Key_Space` 处理器（10 处）逐个对照规则——视频侧只有
RangeChip（转发播放）、连续分段（第五十三批已修）和 `VideoTaskTabs`（标签导航，Space 激活符合
ARIA 标签惯例，不是播放动词）；图片侧没有播放动词，FadeBlendBand/FolderPairSidebar/ImageTaskTabs/
ImageViewport/InspectorTabButton/MetricTimelineLane 的 Space 激活属于正确语义。**无需再改**。

**Space 一致性补漏（第五十三批）**：`TransportBar` 的连续播放分段（流畅优先/逐帧完整）仍把 Space 当作
自身激活键，与“Space 恒为全局播放/暂停”的规则冲突（注释还写着“与 RangeChip 同规则”，而 RangeChip
早已只认 Enter/Return）。已改为 Enter/Return 激活、Space 转 `playbackRequested()`；OSC 用例改为断言
Space 后连续策略调用数不变。`ui.player_osc` 与 17 项传输/播放/Space 合同通过。

**验证缺口（第五十一批发现）**：第五批把 Space 定为全局播放/暂停、图标传输按钮移出 Tab 链时，
只更新了 `ui.MainQmlContractTests`；`ui.player_osc` 里两条旧契约（Space 触发 RangeChip、传输按钮在
Tab 链）一直红着，因为后续的“全量”只跑 `ui.MainQmlContractTests`。第五十一批按 `-TestGroup Ui`
跑 747 项时暴露，已按现行契约更新这两条断言并通过。**教训**：改共享输入契约时，`-TestRegex` 的
“全量”不等于全仓；要么跑 `-TestGroup Ui`，要么显式列出受影响的 QML 套件。
另：同一批 group 运行（`-j 2`）里 `ui.ImageWorkspaceManual` 的笔刷光标用例失败，串行重跑通过；
修正 OSC 后重跑整个 `-TestGroup Ui`，**747/747 通过**（699.78 s，`-j 2`），说明该失败是单次抖动而非回归。

**后续（第四十二/四十三批）**：`?` 现在是真正的开关（同一按键打开/关闭），头部提示改为 “Esc / ? 关闭”
并带 objectName；合同用例分别验证“重开后按 ? 关闭”和“提示文本同时含 Esc 与 ?”。
两次都做了负向控制：去掉 QML 分支/对象名时用例分别报 “pressing ? again must close the help” 和
“dismissHint != nullptr”。

### 帮助重开后的键盘焦点（2026-12-01 第二十批，已修）

第十批把焦点交给滚动表格时用的是 `Component.onCompleted`，它只在内容首次创建时执行一次：
关闭帮助再打开时，表格不会再取得焦点，方向键不再滚动。

| 修复 | 证据 |
|---|---|
| 表格在创建时把自身登记到 `control.scrollItem`；`onOpened` 在重开时通过 `Qt.callLater` 把焦点交回表格（首次打开仍由 `Component.onCompleted` 负责）。 | 合同用例在 Escape 关闭后重新打开，记录 `contentY` 再按一次 Down，断言恰好增加 32 px；只断言“大于 0”会因关闭前的滚动位置而误判为通过。 |

### 重构后全量复验（2026-12-01 第十五批）

切片 5–7（十字线、A/B 芯片、擦拭半屏）连续改动了 `ImageWorkspace.qml` 的组件边界，因此在
`d4f662d` 上做一次全量复验，而不是只跑受影响子集：

| 检查 | 结果 |
|---|---|
| `ui.MainQmlContractTests` 全量串行 | **202/202 通过**（578.85 s，preset 默认串行） |
| `ui.ImageWorkspaceManual` | 通过（26 s 级） |
| QML format/lint（各切片提交前） | 通过 |

结论：三次抽离没有改变合同可观察的行为（对象名、几何、键盘、拖放、关闭菜单均仍由原用例覆盖）。

### CQ-01b 收口（2026-12-01 第三十九/四十批）

四个大组件（探针十字线、A/B 芯片、擦拭半屏、紧凑溢出菜单）已全部移入独立文件，各自只依赖显式属性或
一个上下文对象；`ImageWorkspace.qml` 从 7173 行降到 6623 行。剩余内联组件（`ModeChip`、`HudCommandButton`、
读表族等）要么实例多（每个实例 8-10 个属性），要么依赖同文件兄弟 id，抽离成本高于收益，**按设计保留内联**。
在 `6ca1c8a` 上重跑全量合同：**202/202 通过**（587.82 s，串行）。

### CQ-01b 切片 8：紧凑溢出菜单抽离（2026-12-01 第三十八批）

| 修复 | 证据 |
|---|---|
| `CompactMoreMenu`（约 300 行、37 个成员）移入独立文件，工作区用一个 `QtObject`（`compactMenuContext`）集中暴露 17 个只读状态、3 个对象引用（`imageReview/imageEdit/reviewShell`）和 20 个函数包装；菜单只接收 `required property var context`。保留懒创建路径（`compactMoreMenuComponent.createObject(anchorItem)` + `popup(anchorItem)`），对象名与子菜单不变。`ImageWorkspace.qml` 总行数 6930 → 6623。 | 受影响的紧凑菜单/图像编辑/菜单合同 19/19；`ui.ImageWorkspaceManual` 通过；QML format/lint 通过。 |

**旧计划（已完成）**：菜单是 ~30 个 `VcsMenuItem` 的平铺列表，
每行读 `control.*` 并调用 `control.*Requested()`，共 37 个成员。做法：
1. 在 `ImageWorkspace` 里建一个 `QtObject` 上下文，集中 37 个绑定与函数；
2. 菜单只接收一个 `required property QtObject context`，改用 `context.xxx`；
3. 保持现有的懒创建路径（`compactMoreMenuComponent.createObject(anchorItem)` + `popup(anchorItem)`）；
4. 菜单移入独立文件并登记 qrc；
5. 回归锚点：`MainQmlContractTestsImageEdit.cpp` 的 `imageCompactMoreButton → compactMoreMenu → imageCompactEditToggleItem` 路径，随后跑一次全量合同。
下一步若要继续 CQ-01b，只剩 `CompactMoreMenu`（319 行、37 个成员、1 个实例）这一处大组件；
读表族（`ReadoutGroup/ReadoutField/SourceReadout/DeltaField`）依赖同文件内的 `pairReadoutFlow`
与 `pairPixelReadout` id，且 `ReadoutField` 有 8 个实例，抽离成本高于收益，暂缓。

### 快捷键帮助在小窗口不可达（2026-12-01 第十批，已修）

| 修复 | 证据 |
|---|---|
| `ShortcutHelpOverlay` 原本是一个裸 `Column`：窗口比表格矮时，弹窗把最后几行（静态鼠标动词）推出屏幕，既无滚动也无键盘路径。改为 `Flickable` + `VcsScrollBar`，弹窗高度封顶到 overlay 高度 − 24；滚轮、拖动、方向键（32 px）、PageUp/PageDown、Home/End 都可滚动，表格创建后自动取得焦点。 | 合同用例 `ShortcutHelpFitsAndScrollsOnAShortWindow`：900×520 窗口（测试内解除最小高度）下断言弹窗高度 ≤ 窗口 − 20、`contentHeight > height`、End 到底、Home 回顶、Down 恰好 32 px；负向控制去掉高度封顶后报 `actual: 640 vs 620`。`ShortcutHelpMatchesBoundShortcuts` 与 `ImageShortcutHelpDescribesTheRealEntries` 仍通过。 |

**方法**：这类“弹窗内容比屏幕高”的缺陷在鼠标大窗口下不可见；审计时先问“最矮窗口 + 最长列表”的组合，
再决定是否需要滚动容器。QML 的 `Popup` 不会自动裁剪内容，`Column` 也不会。

### 长菜单在矮窗口溢出（2026-12-01 第十一批，已修）

用同一方法查菜单：400 px 高的窗口里，文件菜单高 465 px，最后几行被推出窗口，样式的内容
`ListView` 因为 `contentHeight == height` 不进入可滚动状态。

| 修复 | 证据 |
|---|---|
| `VcsMenu` 把高度封顶写进 **`implicitHeight`**：`QQuickMenu` 打开时会用 implicitHeight 赋值 height（会替换普通 `height` 绑定），所以封顶必须落在 implicitHeight 上；封顶后样式的 ListView 自动 `interactive`，滚轮/键盘可滚动。保留 160 px 下限，避免布局早期 `parent.height == 0` 时算出负尺寸（曾导致弹窗尺寸协商卡死、用例 120 s 超时）。 | 用例 `LongMenuFitsAndScrollsOnAShortWindow`：900×400 窗口里菜单高度 ≤ 窗口 − 10、`contentHeight > height`、`interactive == true`；负向控制（去掉封顶）报 `actual: 465 vs 390`。菜单/快捷键/帮助相关 15 项合同用例全过，`ui.MainQmlContractTests` 全量串行 **202/202**。 |

**教训**：Qt 的 Menu 用 implicitHeight 决定打开尺寸，直接改 `height` 会被打开逻辑覆盖；
排查“改了没效果”时先确认属性是否被上层命令式赋值覆盖。

**更正（第二十五批）**：上面的封顶读的是 `parent.height`，但菜单的 QML `parent` 是菜单栏条目
（约 30 px）或 `createObject` 的锚点按钮，不是 overlay——结果所有菜单被压到 160 px 下限，
在 640 px 窗口里也带滚动条。已改为读 `parent.Window.window.height - 24`，无窗口时才回退到
parent 高度；合同用例增加“封顶后菜单高度 > 200 px”断言（旧断言只接受“不超出窗口”，
160 px 也能通过，所以没抓到）。菜单/图像编辑合同 15/15，QML format/lint 通过。

## 后续能力与更新规则

未启动的运动/纹理/时间指标、配方批处理、标签变换接线、数据谱系等继续保留在
[能力索引](capability-ledger.md)及[长期路线](../CompareStation_长期产品与技术路线_2026-10-10.md)。
它们不是已经批准的每批前置条件。生成帧规则来自用户提供的协议；媒体范围、三源默认布局、
SAM2 发布方式等取舍以决策登记册为准，不能由文档清理擅自改判。

新问题更新对应行；关闭时记录解决行为、提交/差异、验证范围与结果，以及剩余限制。
局部修复按影响范围验收，不要求先清完本页。历史取证可用
`git show 4ca3abb:docs/engineering/visual-review-backlog.md`，更早状态用 `git log -- <路径>` 查找。
- **UX-IMG-REDO-01（待复核，间歇；2026-11-27 已加焦点前置断言，下次失败会区分"和弦未送达"与"处理函数未执行"）**：`ui.ImageWorkspaceManual` 的
  `test_ctrl_z_and_ctrl_y_drive_the_edit_history` 在**全量**里失败过一次，断言是
  `Ctrl+Shift+Z redoes`（`redoCalls` 期望 1）。同一套件**隔离连跑 2/2 通过**，
  另一次全量里该套件也通过过。目前**机制未知**：已确认只有一处重做 `Shortcut` 注册
  （`ImageWorkspace.qml:5500` 附近），菜单文本 `Ctrl+Shift+Z / Ctrl+Y` 只是显示。
  下一步实验：在全量负载下重复该套件 5 次并记录 `keyClick` 时的 `activeFocus`；
  若复现，检查 `Ctrl+Shift+Z` 是否与其它 `Shortcut` 或输入法抢同一序列。
- **A3（提示与停靠面板）**：**收盘，无缺口**。`noticeWidth = stageRight − stageLeft − 48` 且栈右对齐 `stageRight − 16`，
  故栈左边缘 ≥ `stageLeft + 32`，构造上不可能盖住面板；`tst_player_osc` 的
  `test_refused_open_notice_announces_its_reason` 守住宽度钳制（反例：去掉钳制后实测 552 → 失败）。
- **UX-A11Y-PANELS（已解决，2026-11-26）**：QML 里 10 处错误/警告面板（`Theme.errorPanel` / `Theme.warningPanel`）
  对可访问名的处理不一致。已逐个修掉 4 处（`OpenFailureNotice`、`ComparisonViewport` 的保留帧 banner、
  舞台遮罩标题与详情、差异不可用面板），其余还**没有逐处核对**。
  做法建议：一次把所有错误/警告面板列出来，逐处判定"是否需要被朗读"，需要的补 `Accessible.name` 并进
  `check-accessibility-anchors.ps1`；不需要的写明理由，避免下一轮又从头判断。
- **UX-IMG-COMPACT-ERR-01（已解决，2026-11-27）**：紧凑档 `imageCompactErrorNotice` 的宽度来自手工累加的 `rowRemainder`（有 60 px 下限，行高已改为固定值以避免绑定环）。**带错误文本时整行是否溢出未验证**：`errorText` 为只读，源自 `imageReview.errorText`，QML 夹具无法注入错误态。关闭方式：加一个能设置控制器错误状态的夹具/接缝后补用例，不要用"错误恒为空"的断言凑数。
- **DOC-TABS-01（已关闭，文档正确；2026-11-27 更正）**：`docs/product/visual-review.md` §2 写"视频、图片标签上限**各为 12**"。
  - **视频一半成立**：`tests/component/ui/VideoTaskHostTests.cpp` 的 `ThirteenthTabIsRejectedUntilATabCloses` 打开 12 个后第 13 个被拒，错误信息含 "12"。
  - **图片一半没有依据**：`src/ui_qml/src/workspace/ImageTaskHost.cpp`、`include/dvs/ui/ImageTaskHost.h`、`tests/component/ui/ImageTaskHostTests.cpp`、`qml/Main.qml` 里都**没有** 12 或任何标签数上限；`ImageTaskHost.h:68` 提到的 limit 是"任务/堆内存"限额，不是标签数。
  - 两种可能：**(a)** 图片标签确实无上限 → 文档错，应改文档（或补实现）；**(b)** 上限在尚未搜到的应用层。
  - 关闭方式：先确认 (a)/(b)，再决定改文档还是补实现。**不要直接照文档数字加一个上限**——那会把一个未经确认的文档句子变成代码约束。
## 窄屏（≤ 900 px 逻辑宽）布局缺陷（2026-11-27 新发现）

| 编号 | 状态 | 内容 |
| --- | --- | --- |
| UX-SIDEBAR-01 | **已修（`fd5b429`）** | 真因不是"头部过高"，而是**测量了未重新布局的中间态**（positioner 只在 polish 阶段更新，harness 不出帧）。头部改为锚定+显式高度，档位几何同帧生效；稳态几何与原本正确值逐像素一致（118/60），信息无损失。用例 PASS，契约 180/180。 |
| UX-SIDEBAR-01 | **已修（`fd5b429`）** | 真因不是"头部过高"，而是**测量了未重新布局的中间态**（positioner 只在 polish 阶段更新，harness 不出帧）。头部改为锚定+显式高度，档位几何同帧生效；稳态几何与原本正确值逐像素一致（118/60），信息无损失。用例 PASS，契约 180/180。 |
| UX-SIDEBAR-01 | **已修（`fd5b429`）** | 真因不是"头部过高"，而是**测量了未重新布局的中间态**（positioner 只在 polish 阶段更新，harness 不出帧）。头部改为锚定+显式高度，档位几何同帧生效；稳态几何与原本正确值逐像素一致（118/60），信息无损失。用例 PASS，契约 180/180。 |
| PERF-01 | **已修复等待窗口**（`6871a5b` + `df2f7db`；D-043 + `d183eab` + `a95f59f`） | 上传**CPU 暂存**跨帧复用（稳态零增长，有可失败计数测试）；**发布态存储判为设计必需**（不可变帧集 + 旧集仍可被持有的竞争风险），已加守卫用例防"优化掉"。2026-12-01 用真机基准测出真正的瓶颈是发布前的 1 ms 等待被量化成 ~15.3 ms 定时器 tick，已改为有界自旋后回退（详见「当前缺口」表的 PERF-01 行与数字）。**未验证**：真实播放会话中的软件解码端到端表现。

| RES-17PX | **已测清（`c61007f`）** | 139 = 4 + 42 + 13 + 76 + 4，残差 0；旧算式的 80 px 是**非紧凑档**栏高。守卫用例钉住分解 + 三个内边距非负。 |

| UX-IMG-REDO-01 | **已定性并补覆盖（2026-11-27）** | 异步失败路径行为正确；补了空掩膜的异步用例，负向控制可失败。 |
| UX-JOG-01 | **已修复，待真机走查**（2026-11-27，`24e0d2b`） | 加速期间 **jog HUD 只显示标称速率**（`◀◀ 1.0×`），而实际每个帧间隔走 5 帧。修复：`JogStateMachine::stepFrames()`（1 或 5，由 `poll()` 维护，阈值只此一处）经 `ReviewController.jogStepFrames` 与既有 `jogStateChanged` 投到 QML；加速时追加 ` · 5 帧/步`（`◀◀ 1.0× · 5 帧/步`），无障碍名为 `反向 1.0 倍，每步 5 帧`，未加速与释放后文案不变。验证：`ui.MainQmlContractTests` 179/179（新用例断言加速前/中/后与无障碍名）、`ui.JogStateMachine` 与 `ui.JogKeyHandler` 24/24、`ui.ReviewControllerTests` 107/107、`ui.player_osc` 通过、format / format-check / QML format-check / QML lint 全 0；负向控制把 `stepFrames_` 硬编码回 1 后，新用例在 "after 300 ms of walking the jog HUD must name the effective five-frame step"（Actual: false）失败。仍待真机走查。 |
| ~~UX-JOG-02~~ | **已撤回（2026-11-27）** | 按下到加速 550 ms（250 按住 + 300 走带）是**有测试钉住的设计**，且与系统键盘重复约 500 ms 同量级；见 D-045。**没有参照点就判"太慢"是我的错**。 |
| CQ-01b | 进行中（切片 1–4 完成） | `ImageWorkspace.qml` 6619 行（2026-12-01 复核）。切片 1：11 个 `Shortcut` → `ImageWorkspaceShortcuts.qml`。切片 2：淡化带 → `FadeBlendBand.qml`（183 行）。切片 3：`InspectorTabButton.qml`（69 行）与 `StatusBadge.qml`（93 行，紧凑档改为显式属性）。切片 4：`EditRailButton.qml`（64 行；组件体 0 次 `control` 引用——此前台账的“79 次引用”统计的是实例区，不是组件体）。四个新文件均已登记 qrc；`ui.ImageWorkspaceManual` 全量通过，受影响契约子集 12/12。**下一刀候选**：`WipePane`（853 行，组件体本身引用 `control` 233 次，需先收敛属性面）；`CompactMoreMenu` 148 次同理。**搬不动的部分**：根 `Keys` 处理器（焦点附着 + 两个局部 id），需独立切片。 |
| INFRA-COUPLING-01 | **已修（2026-11-28）** | 新增 `EveryImageViewportIsWiredToItsWorkspaceAndCommandHud`：遍历所有带 `workspace`/`commandHud` 的子项并断言非空。负向控制：删掉一个 `workspace: control` → 该用例失败；恢复后通过。 |

| INFRA-NORENDER | **已修（2026-11-28）** | `settleContextMenu()` 现在在测量前循环 `waitForRendering` + `grabImage` 强制渲染一帧。`^ui\.video_file_sidebar\.` 由 24/17 → **全绿**，断言一条未改。 |
| CQ-TESTSPLIT | **已完成（`3e83022`）** | 19,366 行拆为 15 个主题 TU + 共享头 + runner，最大 TU 1,722 行。**独立复核**：用例合计 180；`/bigobj` 仅存注释；`release` 编译 exit 0 且 `build.ninja` 中 `/bigobj` 0 次。 |
> **已知验证边界（2026-11-28）——「全绿」不等于「全部验证过」**
> 本会话达成 dev 全量 **1594/1594** 与 release 无拐杖编译，但这些**从未被真实执行过**：
> 1. **真实 D3D11VA 硬件渲染**：dev preset 按硬件标签排除相关套件，本机**既未执行也未跳过**——没有硬件解码/呈现、没有真实帧集发布、没有真实 GPU 上传路径的观测。
> 2. **真实键盘自动重复**：jog 加速由 `JogStateMachine` 状态机 + 契约用例验证（阈值 250/300 ms、加速后 5 帧/步），**不是真按键**。真机自动重复速率、Esc 打断时序均未观测。
> 3. **真实 Windows 高对比度主题**：22 个映射键 + 可读性兜底有单测与语义守卫，但**没有在真系统主题下看过实际像素**；系统调色板读取（`SystemAppearance`）只在被测桩上验证。
> 4. **真实多显示器/DPI 切换**：本机屏幕在会话期间从 819×614 逻辑变到 2194×1234@175%，说明该路径**确实会变**；所有布局验证都只在"当前这一个"尺寸下做过，跨 DPI 切换的运行时行为未测。
> 5. **打包产物的人工体验**：zip 通过 15 项包检查与启动检查，但**没有人真正点过**界面（用户手上那份即为此用途）。
> **纪律**：以后任何"已验证"的说法，必须能回答"在哪台机器、什么显示环境、真实还是桩"；本文件存在的目的就是不让人把上面的 1594/1594 误读成"全部都验证过了"。
> **两条负载敏感用例：定性为并发抖动，不是回归（2026-11-28）**
> `-TestJobs 2` 的全量跑出 **1593/1595**，两条失败：
> - `application.PlaybackCoordinatorTests.VfrSlowDecodeCatchUpSkipsCompleteFrameSetAndPreservesFinalSemantics`
> - `ui.MainQmlContractTests.CopyComparisonButtonPutsBarePictureOnClipboard`
> **采样（n=3，同选择器、同 `-TestJobs 2`）：3/3 全部通过**；两条**单独跑也通过（2/2）**。
> 更早一次全量（同样 `-TestJobs 2`）是 **1594/1594** 全绿。所以：**这两条在并发负载下偶发失败，1/2 次全量出现**——**不是**我这次无障碍改动引入（该改动只加只读字符串属性与 attached 元数据，不碰解码与剪贴板）。
> **判据与处置**：
> - 记录 `INFRA-LOADFLAKE-01`：两条用例的**全量并发失败率约 50%（1/2）**，隔离 **3/3 通过**。
> - **纪律**：验收用的全量必须用 **preset 默认串行**（`-TestJobs 1` 或省略），`-TestJobs 2` 只作压力模式；**不得用压测结果宣称回归，也不得用它宣称全绿**。
> - 下一步：若串行全量也出现，则升级为真实抖动并追根因（VFR 追赶用例涉及时序、剪贴板用例涉及窗口焦点）。

**INFRA-CLICKTAP / INFRA-CLICKTAP-01（2026-11-30 已验证）**。Windows 实窗用例 `ImageCopyColorButtonCopiesTheVerifiedFrozenSample` 经 QtTest 的窗口鼠标入口右击 A 图像素 (16,16)，原生菜单出现在点击点，左击 Hex 后系统剪贴板读回 `#7B2D43FF`。设置 `DVS_REVIEW_EVIDENCE_DIR` 可导出 `image-pixel-copy-960.png`。QML 渐变图用例另在 (4,5) 验证 `#4F6911FF`，同时覆盖右拖返回起点、分割线两侧取样和素材替换后的菜单关闭。

分割视图中的 B 原图为 32×48、A 原图为 64×64 时，`test_overlay_card_coordinates_use_the_sampled_sides_grid` 验证光标落在 B 的 (8,24)，状态栏与冻结样本保留 B 色值，A 标为未对齐。`test_stationary_overlay_probe_tracks_the_picture` 用渐变图验证静止光标下的缩放、平移和分割线换侧取色。

`ImageWipeCompositesEachSideOverTheViewportBackground` 读取实际窗口像素，覆盖左右和上下分割。白底上，B 的全透明区显示白色，半透明蓝色显示浅蓝色。开启网格后，A 的格线也止于分割线。

`ImageFadeSliderInterpolatesBothImagesOnTheSelectedBackground` 实际点击淡化滑杆的 0%、50% 和 100%，在黑白两种背景上读取窗口像素。每张图包含全透明、半透明和不透明区域，九种组合同时覆盖两端的原图显示和中点的混合颜色。

图片采样与倍率读数共用实际绘制尺寸。48×48 图片在适应窗口下已超过 800% 时，实窗回归验证了源像素边界与网格线。并排适配时两图分别报告倍率，分割和淡化模式可报告 B 的横纵倍率。状态栏为端点和混合态预留相同宽度，拖动滑杆时画布保持稳定。
