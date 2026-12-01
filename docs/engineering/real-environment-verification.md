# 真实环境验收走查清单（runbook）

创建日期：2026-10-20；维护：2026-10-25。本页是执行方法，不维护全局“全部未执行”状态；
每项结果以具体候选的记录为准。
本文只写"如何验"：素材、命令、环境身份、判据、证据落点。发现的问题记入
[问题台账](visual-review-backlog.md)，不在本文平行记录缺陷；结论必须绑定提交、
工作区 diff 与素材，格式见[可复现基线记录](reproducible-baseline.md)。
行号与键名为 2026-10-20 校对值，执行前以当前代码为准。

执行位置受[测试环境分离](test-environment-separation.md)约束：GPU、物理显示与
可见窗口项不在主力机自动执行，只在用户安排的独占时段进行。WARP、VM、
GameViewer/Oray 等虚拟显示适配器不能替代物理显示、硬件解码及性能验收证据；预检与硬件协议见
[self-hosted runner](../self-hosted-runner.md)。是否缺少某项当前候选证据由
[问题台账](visual-review-backlog.md)与发布记录判断，历史版本通过不能转移。

## 0. 通用规则

- 证据统一落点 `out/verification/real-env-<日期>/`（一个日期一个子目录，附
  环境身份表）。门禁脚本自身的日志已写在 `<FixtureRoot>\results\<RunName>-*.log`，
  归档时引用路径，不复制内容。
- 每个时段开始先填 §1 环境身份表，再执行任何条目；身份不全的结果按 unknown 处理，
  不事后补记。
- 每条目的"通过判据"是最小判据：判定通过后仍要把原始证据留档，供后续
  同提交复核。

## 1. 环境身份（每次会话必记）

| 字段 | 来源 |
|---|---|
| 提交 SHA、工作区是否 dirty、构建类型 | 门禁摘要 `BUILD sha=… dirty=… type=…` 行自动输出；走查类条目手记 `git rev-parse HEAD` + `git status --porcelain` |
| GPU 型号与驱动版本 | 手记（如 RTX 4090 / 32.0.16.1074，以当日实测为准） |
| 物理显示器型号、连接方式、刷新率 | 手记；脚本只记录 `screen_refresh_hz`，型号与 PCI/虚拟归属必须手记 |
| DPI 缩放、多屏拓扑 | 手记 |
| 系统 HDR / Advanced Color 状态 | 手记（每次记录，不沿用旧机器状态） |
| 显示路径 | 门禁 `-DisplayPath physical/remote/unknown` 参数 |
| 比较模式、播放档、排除区间 | 摘要 `PLAY`/`JOG` 行与报告 `play.timing_scope`、`play.system_presentation` |
| 素材 SHA-256 | diff 配对由 contract 自动核对；其余素材首次置备时各记一次 |

## 2. 性能四门槛门禁

### 2.0 前置准备

1. 硬件预检（约 1 分钟，必须先过）：
   `.\tools\testing\test-hardware-runner.ps1 -MinimumRefreshRate 120`
   输出 `DVS_HARDWARE_RUNNER_READY` 才继续；交互桌面 + PCI 显卡驱动的 ≥120 Hz
   物理输出，不得用虚拟显示或降刷新率绕过。
2. 构建（走 wrapper，约 10–20 分钟，可安排在占机时段外）：
   `pwsh tools/build/build.ps1 -Preset release`，
   得到 `out\build\release\bin\CompareStation.exe`（GUI 可执行；`--ui-performance`
   只由它处理。`CompareStationCli.exe` 仅用于 `--startup-check` 冒烟）。
3. 素材：门禁默认从 `out\performance`（或 `DVS_PERFORMANCE_FIXTURE_ROOT`）读取。
   脚本会把子进程的设置文件指向本次运行的日志目录（`DVS_PERFORMANCE_SETTINGS_FILE`），
   所以门禁不会把你自己的「最近素材 / 续播」历史写脏；该文件随运行产物一起保留。
   执行前核对以下素材是否齐备及其哈希，不沿用旧任务的缺失结论：

| 文件 | 用途 | 置备方式 |
|---|---|---|
| gate-1080p60-a/b/c.mp4 | 1/2/3 源 1080p60 | `pwsh tools/testing/generate-performance-fixtures.ps1 -Ffmpeg <ffmpeg.exe>`（默认 300 s 门禁时长 + 5 s 余量） |
| gate-1080p60-diff-b.mp4 + .contract.json | diff 模式配对 | 同一脚本末尾自动调用 `generate-performance-diff-fixture.ps1` 生成并带哈希契约 |
| gate-1080p60-rot90-a.mp4 | 旋转元数据 | 同一脚本生成（`-display_rotation 90`，只改显示矩阵，不改编码像素） |
| gate-1080p120-a/b/c.mp4 | 1/2/3 源 1080p120 | 同一脚本生成 |

**素材时长必须大于门禁时长**：harness 在 `playbackTimer.elapsed() < duration` 时判定 `playback-ended-before-duration`，恰好等长的素材会因最后一帧落在计时器之前而失败（本机实测：300.000 s 素材 vs 300 s 门禁，差 1 帧即判失败）。生成器因此多生成 `-MarginSeconds`（默认 5 s）的尾部。

**素材质量决定门禁的含义**：同一合成画面在 1080p60 下 `-Crf 20` 约 **11.1 Mbps**、`23` 约 7.6、
`26` 约 **4.6**、`30` 约 2.9 Mbps。验收用**典型拍摄/算法输出码率**（3–8 Mbps，即 `-Crf 26` 附近）
才代表用户实际会播放的素材；`-Crf 20` 属于压力上限，用它跑出的丢弃率偏高只能说明上限，不能直接
判产品不合格。第一次实测（`-Crf 20` 素材、`1080p60-2source`）确实出现 **0.72%（129/17871）** 的
丢弃率，超过 0.5% 门槛，但同一次运行还因素材恰好等长而报 `playback-ended-before-duration`；换
`-Crf 26` 素材复跑才能定性。清单里的 `crf` 字段记录每套素材用的质量，跨运行比较前先核对它。

生成器自己会核对：编码器为 H.264、画面 1920×1080、帧率与时长对应的帧数、以及旋转素材确实带 90°
显示矩阵；任一不符即失败，最后打印 `DVS_PERFORMANCE_FIXTURES_READY checks=<n> files=<n>` 并把
`fixtures.manifest.json`（每个文件的大小、SHA-256、帧数、帧率、旋转）写进素材根目录。清单里的哈希
描述**本机这份 FFmpeg 构建**的产物，跨机器重建会变；门禁本身只校验 diff 契约里记录的哈希。
素材内容按来源区分（`testsrc2` / `testsrc` / `smptebars`），便于比较模式看出差异。

4K 不属于门禁矩阵（self-hosted-runner.md 已注明），4K/P010 走 §3.2 人工项。

### 2.1 命令入口

```powershell
pwsh tools/testing/run-performance-gate.ps1 `
  -Profile 1080p60-2source `
  -Executable out\build\release\bin\CompareStation.exe `
  -ComparisonMode side -DisplayPath physical -BuildType release `
  -RunName 1080p60-2source-20261020
```

- Profile 八选一：`1080p60-1source`、`1080p60-2source`、`1080p60-2source-diff`
  （只许 diff 模式）、`1080p60-2source-rotated`、`1080p60`（3 源）、
  `1080p120-1source/2source/3source`。
- `-DurationSeconds` 默认 300；1080p120 组按既有协议用 60（self-hosted-runner.md
  "阻断门槛"段）。
- 单次运行内含 play、held-step、JOG、seek 各阶段；产物为
  `DVS_BENCHMARK_SUMMARY` 块、`DVS_GATE_PASSED`/`RESULT FAIL` 行与
  `results\<RunName>-stdout/-stderr.log`。脚本缺键即失败
  （`requiredReportKeys`，含全部 `jog_*` 键）。

### 2.2 四门槛判据对照

| 门槛 | 判定在哪 | 依据键 |
|---|---|---|
| 组级丢帧 ≤0.5% | `PerformanceHarness.cpp` 在预热后的窗口内按完整帧组计算丢帧率。超过 0.005 或出现跨源错配即失败 | `presented_frames`、`dropped_frames`、`drop_ratio`、`source_split_observations` |
| seek P95 ≤500 ms | 可执行内硬门：`seek_p95_ms > 500` 失败；JOG 释放停稳 `jog_stop_p95_ms > 500` 亦为脚本硬门（EX-02）；`held_step_p95_ms` 仅记录待首基线 | `seek_p95_ms`、`jog_stop_p95_ms`、`held_step_p95_ms` |
| UI 响应 ≤100 ms | 从调用 `play()` 到轮询读到播放态，`playback_response_ms > 100` 失败 | 同一起点计时。`play_call_ms` 记录同步调用返回，`playing_state_notification_ms` 记录 GUI 首次在状态通知中读到播放态。UI 心跳从此后进入持续播放时开始采样 |
| 解码帧缓存 ≤256 MiB | **无脚本硬门，人工判读**：`CACHE` 行 `bytes=`（FrameSet 邮箱缓存）与各源解码后端 `cache_bytes/entries/evictions` 都不得越过现行池。现行池 224 MiB（`ReviewRuntime.cpp:52`；capability-ledger F03 注明旧称 256 MiB 是历史红线不是现行值） | `frameset_cache_bytes`、`frameset_cache_evictions`、`decoder_cache_hit_ratio`、各源 `cache_bytes`；`gpu_peak_mb` 实测或保持 unknown（批次A，路线 §2A） |

环境硬门一并生效：`screen_refresh_hz ≥ 120`、`allHardware`（落到 WARP 即失败）、
关闭 ≤7000 ms、`comparison_mode_verified`、diff 模式亮像素 ≥1%、JOG 结构门
（`jog_legs ≥ 4`、stop 样本数 == legs、forward > 0、`jog_stale_updates == 0`、
`jog_reverse_fps / jog_forward_fps ≥ 0.2`）。任何一项失败整跑即 FAIL。

### 2.3 建议执行集与附加判据

排查提前结束的门禁时，先从 `RESULT FAIL` 读应用报告的原因。`duration_seconds` 是请求时长，
`playback_elapsed_ms` 是实际观察到的播放时长，含预热。预热后中断仍会保留截至中断的呈现、
传输和逐源解码计数。采样窗口没有可计数帧组时，`drop_ratio` 为 JSON `null`。
遇到呈现超时可用 `DVS_PLAYBACK_TRACE` 核对最后一组的发布、开始绘制、确认入队和提交。
GUI 可将多次更新请求合并，单凭 `render_item_updates` 少于发布次数无法判定丢帧。

发布验收按runner协议完成全部适用profile；日常修复只执行受影响的profile。
缓存工作另需以下两项对照证据，不以无关profile全绿为前置
（[缓存优先路线](../plans/cache-first-roadmap-2026-10-20.md) §2A/§2B）：

- 同一段 20 次重复回看：能从报告与 trace 回答命中几次、淘汰几帧、峰值多少、
  预留失败几次。
- 单源 1080p 同段单步反向 20 次：`reverse_window_hits ≥ 8`，且 `exact_seeks`
  下降、`cache_hits` 上升。**注意**：批次B诊断口径未修前，`cacheHitCount` 含
  播放环周转污染，先修口径再取数，否则证据无效。

## 3. 真机走查项

| # | 怎么验 | 通过判据 | 证据 | 依赖 |
|---|---|---|---|---|
| 3.1 真实影片观感（EX-01 前半） | 用户真实 1080p60 素材 2–3 源，side/wipe/diff 各开一次；播放 5 分钟、暂停、10 次 seek、按住 Left 倒退 20 步 | 无可见卡顿/花屏/源间失步；倒退手感与 §2 的 `jog_stop_p95_ms` 量级一致 | 屏幕录制 + 笔记入当日目录 | 独占桌面；真实素材由用户提供 |
| 3.2 4K/P010 反向窗口（EX-01 后半） | 单源 4K（可得则含 P010/10-bit）硬件解码，倒退 20 步 | 每步不整窗重解（trace/诊断 `reverse_window_*`）；`jog_stop_p95_ms ≤ 500`；观察显存不溢出 | 报告 JSON + trace + 显存读数截图 | D-014/D-017 改判素材（临时假设验证项）；4K 不在门禁矩阵 |
| 3.3 多屏 DPI | 双屏不同缩放，拖窗跨屏、跨屏后进入各比较模式 | 无模糊/错位/命中偏移，控件可达 | 跨屏前后截图 | 双物理屏时段 |
| 3.4 读屏 + 键盘 | NVDA 或 Narrator；仅键盘完成 Open→Play→Pair→Wipe→Timeline→Range→Help | 控件名称/值被播报、焦点环可见、无逐帧朗读轰炸（时间线当前位置的可访问值仍见台账A11Y-01） | 朗读记录/笔记 | 已有 `Accessible.*` 契约测试为前置，非替代 |
| 3.5 触摸/手写笔 | 触摸走带按钮、视口捏合缩放/平移、长按逐帧 | 命中即响应，无 hover-only 死区 | 录屏 | 触屏设备 |
| 3.6 系统高对比度 | 开启 Windows 高对比度主题运行主窗与对话框 | 文本/控件边界/焦点可辨，语义色不塌 | 截图 | — |
| 3.7 COLOR5 显示链路 | 按[颜色契约](image-color-contract.md) COLOR5 边界验证：SDR 桌面、跨显示器移动、睡眠唤醒、HDR/Advanced Color 开启 | 应用对未验证环境显示明确"未验证/降级"状态，不出现错误成功标记；判据细则见 [image-color-contract §7](image-color-contract.md)，此处不复制 | `displayColorEnvironmentVerified` 状态截图 + 显示器身份手记 | COLOR4转换路径及独立参考样本就绪 |
| 3.8 窄窗 960×640 截图 | 重跑 `MainQmlContractTests.ChromeGeometryAndScreenshotEvidence`（1440×900 与 960×640 两档实抓），另用真实素材在 960×640 手动截图 | 无重叠/裁断/不可达（契约用例已有几何断言，人工复核像素证据） | 沿用既有落点 `out/verification/ui-audit/`，本次另存日期副本 | **UX-13 轮完成**（960×640 折叠重排，[当前UX-13状态](visual-review-backlog.md)）；重排前截图不验收新布局 |
| 3.9 EX 系列其余人工项 | EX-05：真实模型 + 真实图走抠图，看边缘软硬与小目标；EX-03/04/06/07/08 契约测试已锁，真机只抽验一次交互 | EX-05 无硬二值锯齿、无模型时不假成功；其余与契约断言一致 | 截图 + 笔记 | EX-05 需可用模型路径；无模型时只能验证入口降级，不能验证模型质量 |

## 4. 按依赖安排执行

发布按runner协议完成全部适用profile；日常修复按影响范围选项，不先跑无关硬件矩阵。
缓存对照依赖批次A/B诊断口径，COLOR5依赖颜色转换与独立参考样本；
键盘/读屏、窄窗和普通弹窗走查只要求相应交互桌面，不以120 Hz显卡或性能全绿为前置。
性能项才要求专用物理显示协议。安排时间基于本次素材和范围，不沿用旧整轮占机估计。

截图保留DPI/DPR、窗口实际几何与自然启动条件；UX-13已实现，但旧截图不认证新布局。
记录方法见[可复现证据](reproducible-baseline.md)，失败与缺证据更新[问题台账](visual-review-backlog.md)。
