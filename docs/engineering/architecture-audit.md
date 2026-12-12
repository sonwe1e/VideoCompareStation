# 播放协调、模块边界与测试并行度审计

基线为 `6f82a63`，实验在包含本地规则改动的 Windows 工作树中完成。下文记录本次决策的依据和适用范围。

## 播放状态由谁写入

[播放协调器](../../src/application/src/PlaybackCoordinator.cpp)的工作线程串行处理命令、适配器事件和播放时钟。媒体探测、解码和对齐分析可以并行。关闭入口后，工作线程处理完已入队的命令和关键事件，退出并由关闭方接管剩余状态。保留这一顺序可以在一个位置判断哪些命令仍欠调用方一个结果。

原实现取消了底层工作，但在三种场景下，关闭后都读不到任何命令结果。

| 停机时尚未完成的操作 | 应收到的结果数 | 原实现 | 修复后 |
|---|---:|---:|---:|
| 打开文件，等待两路探测 | 1 | 0 | 1 |
| 等待提供方确认关闭 | 1 | 0 | 1 |
| 精确定位与后台序列对齐同时进行 | 2 | 0 | 2 |

现在，两个外部所有者并发调用 `shutdown()` 时，都会等到清理结束。已接收的关闭成功事件仍按成功处理。未完成的命令分别得到一次 `Closed`。最终快照清除未完成的请求和分析进度，定位中断时保留最近展示的帧。发布回调只应安排异步工作，从协调器工作线程重入关闭会导致自等待。

对应的[回归测试](../../tests/unit/application/PlaybackCoordinatorTests.cpp)覆盖了确认先到、并发到达、停机后到达，以及两个关闭方同时等待。测试使用可控的适配器，不能证明所有真实设备的回调时序。

## 模块边界

[CMake 检查](../../cmake/Architecture.cmake)按项目依赖方向判断直接链接和接口链接。允许的依赖可以使用别名或条件表达式。旧检查漏过了五个反例，包括接口反向链接别名、包在 `LINK_ONLY` 内的别名、核心层引入 Qt Core 依赖包、未登记的嵌套目标，以及路径中圆括号导致的漏检。

[最小工程](../../cmake/CheckArchitectureTests.cmake)在配置阶段验证合法依赖能通过、违规依赖因指定原因失败。检查识别表达式中的字面目标名，无法穷举运行生成阶段才拼接出的名称。核心构建仍单独验证平台隔离。

## 测试并行度

同一台机器上，测试进程限用相同的 4 个逻辑 CPU。预热一次后，以 2、4、4、2、2、4 的顺序运行 104 项播放协调测试，记录 CTest 报告的实际耗时，不含编译和环境初始化。

| 并行任务数 | 三次耗时（秒） | 中位数（秒） | 332 项核心组单次耗时（秒） |
|---|---|---:|---:|
| 2 | 7.90、7.46、7.95 | 7.90 | 15.53 |
| 4 | 4.03、3.98、3.82 | 3.98 | 7.57 |

因此只调整 `core-dev` 的筛选测试，默认每个已分配的逻辑 CPU 运行一个测试进程。完整预设、交叉预设、桌面测试、编译任务和 CPU 亲和性预算保持原设置。`-TestJobs 0` 可恢复预设并行度。这里没有测量视频播放或显示性能。

复验时先构建核心目标，再用同一测试集对照运行。

```powershell
pwsh tools/build/build.ps1 -Preset core-dev -Test -TestGroup Core
pwsh tools/build/build.ps1 -Preset core-dev -TestOnly -TestRegex '^application\.PlaybackCoordinatorTests\.' -TestJobs 2
pwsh tools/build/build.ps1 -Preset core-dev -TestOnly -TestRegex '^application\.PlaybackCoordinatorTests\.' -TestJobs 4
pwsh tools/build/build.ps1 -Preset core-dev -TestOnly -TestRegex '^quality\.architecture$'
```

## 后续验证与优化

### 命令等待有多长

旧实现每次都先取关键事件。测试在每次处理后补入一个事件，即使队列只有一个待处理事件，第一条命令仍被连续越过了 257 次。这个调度可以无限重复。

现在，调度器第一次看到队首命令时，记下当时等待的关键事件数，最多记 256 个。每次取出关键事件，剩余计数减一。新到事件按先后顺序排入下一批，不能增加本批计数。计数为零就取出一条命令。因此，工作线程持续取得进展时，队首命令最多等待 256 个关键事件。关键事件之间仍按原顺序处理。

`ContinuousCriticalTrafficCannotStarveQueuedCommands` 分别从 1 个和 256 个关键事件开始持续补入，核对两条命令的顺序和最后的设备代次。这个界限按取件次数计算，无法限制单次处理的耗时。实时进度通知仍按最新值合并，未获得相同的等待保证。

外部生产者在队列达到 256 个事件时等待。适配器也可能在协调器工作线程上同步回传取消结果。此时只有该线程可以腾出空位，等待会导致死锁。允许这种回调将结果追加到队尾，队列可以暂时超过 256，处理当前命令时不会递归处理回调。`InlineAdapterTerminalCannotWaitForItsOwnConsumer` 在队列满时触发同步取消，修复前回调超时，修复后命令收到取消结果。

### 去重历史占用多少空间

[命令历史](../../src/application/src/CommandHistory.h)按会话和代次分开记录互不相邻的闭区间。只有已在区间中的编号会被判重。新编号可以创建区间、延伸一端或连接两个区间。间隙仍然有效，旧命令不会因为经过一段时间而重新生效。工作线程退出后释放记录。

可以按提交次数归纳验证。初始区间集合为空。假设前一次提交后，各区间互不重叠且不相邻，恰好覆盖已提交的编号。对新编号 x，在同一会话和代次内，只有起点不超过 x 的最后一个区间可能包含 x。命中时集合不变。未命中时，只有左右邻居可能与单点区间 [x, x] 相邻。合并所有相邻区间只增加 x，且恢复区间互不相邻的条件。实现用较大端点减去较小端点判断相邻，避免在最大编号上加一。

同一会话和代次内，连续 10 万个编号的存储记录从 10 万条降至 1 条。[测试](../../tests/unit/application/CommandHistoryTests.cpp)还覆盖零和最大编号附近的 720 种排列，以及 2 万次与完整集合对照的乱序提交。这里统计的是记录数，未测量进程内存。若保留 R 个区间，空间为 O(R)，查找为 O(log(R+1))。持续提交彼此不相邻的编号或频繁切换代次时，仍会增长。

```powershell
pwsh tools/build/build.ps1 -Preset core-dev -Test -TestRegex 'CommandHistoryTests|ContinuousCriticalTraffic|InlineAdapterTerminal|PreservesCriticalTerminals|SuppressesDuplicateCommands'
```

### 重新加载后为何会显示旧素材

[界面控制器](../../src/ui_qml/src/playback/ReviewController.cpp)曾用裸指针地址判断是否可以复用素材列表和参考源索引。进入加载状态时，旧素材集合已释放，缓存却保留原地址。新集合复用这个地址且解码后端未变时，界面会显示上一组素材。

现在，已验证的素材集合发生切换时就清空缓存，包括切换到空集合。连续播放时仍可复用缓存。[回归测试](../../tests/component/ui/ReviewControllerTests.cpp)在同一存储位置依次构造两个集合，将参考源从 0 切换到 1，修复前读到 0，修复后读到 1。

```powershell
pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex 'ReloadRebuildsSourceInfo|ShellKeepsActiveAndStagedSources'
```
