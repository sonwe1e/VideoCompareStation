# 播放性能与维护

报告用[证据方法](reproducible-baseline.md)绑定提交、构建、素材、GPU 和显示路径。
[硬件 runner](../self-hosted-runner.md)定义门禁，待测项记在[台账](visual-review-backlog.md)。

## 调度、缓存和上传

- 默认 Contextual 解析为流畅优先 RealTime。ReviewEveryFrame 显式保留完整帧组，追赶、丢弃、暂停、
  换代与设备恢复均保留每组身份。分别解读源内重复、播放器跳组、ACK 间隙和物理呈现。
- `SourceFrameCache` 由解码 actor 持有，以完整源身份、帧号、格式和尺寸索引有界 LRU。
  替换与淘汰同步更新索引和字节计数。现行播放池 224 MiB，见 `ReviewRuntime`。反向窗口预算含 seed
  的精确解码，最新精确定位可取消旧预热。检查 `SourceFrameCacheTests` 与 `SoftwareDecoderTests`。
- 源文件健康探测逐代在后台执行，GUI 消费缓存结果。慢文件系统可拉长状态更新，关闭使用共享有界预算。
  `ReviewControllerTests` 覆盖旧代结果、空闲轮询和析构后完成。
- `GpuTransferActor` 可复用 CPU 上传暂存，发布帧组独立持有资源。等待 fence 先短时让步轮询，
  再回退到可取消等待。RTX 4090 的 120 帧组探针（`6871a5b` → `df2f7db`）显示 Windows 计时等待
  主导旧延迟；慢设备在讨论更换等待机制前另测。`GpuTransferActorTests` 保护不可变发布与暂存复用。

## 诊断入口

- [Trace schema](trace-schema.md)定义身份和事件。先对齐 `FrameSetReady`、`RenderDrawStarted`、
  `RenderAckPublished`、`PresentationAcknowledged`、`SnapshotCommitted`；kind 23/24 单列解码。
  ACK 入队是 CPU 侧事件。临时文件捕获完整关闭后才发布，`--ui-performance` 由后台采样线程周期排空。
- `tools/testing/PlaybackTraceGate.psm1` 管进程和追踪验证，`CommandLineArgument.psm1` 提供
  CRT/CommandLineToArgvW 参数引用。导航和比较语义门禁复用这些入口。
- `run-performance-gate.ps1` 输出 `DVS_BENCHMARK_SUMMARY` 与 `DVS_PERFORMANCE_RESULT`。
  脚本把 `DVS_PERFORMANCE_SETTINGS_FILE` 指向本次输出，隔离最近素材与续播。查看分源解码、帧组
  计数、`peak_frame_bytes` 和 JOG 结构。提前结束时记录实际时长；预热内没有帧组时丢帧率未知。
- 支持的 H.264 有机会走软件回退。历史 1080p60 High10 单源短测用 `all_d3d11va=false` 和分源 backend
  确认路径。所有硬解是发布门禁条件，软件数据作为专门证据记录。
