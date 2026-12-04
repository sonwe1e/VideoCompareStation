# 真实环境验收走查

使用[约定的运行环境](test-environment-separation.md)，按[证据方法](reproducible-baseline.md)记录候选提交、
工作区、构建、素材哈希、DPI、刷新率和 GPU/显示路径。原始日志、帧追踪、截图与备注落在当次
`out/verification/` 子目录或门禁脚本报告目录。缺口更新[问题台账](visual-review-backlog.md)。

## 性能与硬件

1. 按 [runner 协议](../self-hosted-runner.md)执行硬件预检，确认登录交互桌面、PCI GPU 和物理 ≥120 Hz
   输出。虚拟屏、WARP 和 CPU 测试保留各自的软件正确性证据。
2. 用 `pwsh tools/build/build.ps1 -Preset release` 构建。性能入口在 GUI 程序
   `out/build/release/bin/CompareStation.exe`，脚本隔离本次设置文件。
3. 用 `pwsh tools/testing/generate-performance-fixtures.ps1 -Ffmpeg <ffmpeg.exe> -FixtureRoot out/performance`
   置备 a/b/c、旋转和 diff 配对，替换示例中的 FFmpeg 路径。核对 `fixtures.manifest.json`、diff
   契约与实际码率。素材时长要超过门禁观测时长，生成器默认预留 5 秒。默认 CRF 20 可用于压力
   测量，曾用 CRF 26 代表较常见的码率。两类结果分别记录。

```powershell
pwsh tools/testing/run-performance-gate.ps1 -Profile 1080p60-2source -ComparisonMode side -DisplayPath physical -BuildType release
```

默认读取 `out/performance`，也可用 `DVS_PERFORMANCE_FIXTURE_ROOT` 指向对应素材。Profile、时长、输出
与门槛以 [runner](../self-hosted-runner.md) 和脚本为准。报告同时保存 `DVS_BENCHMARK_SUMMARY`、
`DVS_PERFORMANCE_RESULT` 与原始日志。

| 边界 | 判定与定位 |
|---|---|
| 完整帧组、组级丢帧 ≤0.5% | `presented_frames`、`dropped_frames`、`drop_ratio` 与跨源错配数。物理刷新另测 |
| seek P95 ≤500 ms | `seek_p95_ms`；JOG 停稳也使用 500 ms 硬门。检查 JOG 样本完整、无过期更新 |
| 起播 UI 响应 ≤100 ms | `playback_response_ms` 从 play 到轮询观察到播放态。`play_call_ms` 和 `playing_state_notification_ms` 补充分段 |
| 帧内存 ≤256 MiB | harness 检查 `peak_frame_bytes`。当前 224 MiB 播放池的分账另核对解码缓存、帧组缓存、淘汰和 GPU 表面 |
| 后端与关闭 | 逐源检查 D3D11VA，确认关闭 ≤7000 ms、对比模式和像素/JOG 结构通过 |

提前结束时先核对实际时长。没有进入计数窗口时 `drop_ratio` 为 `null`。呈现超时从最后一组的发布、
绘制、ACK 和提交追查，见 [trace](trace-schema.md)。缓存改动补做同段重复回看和单源反步对照，记录
命中、淘汰、峰值、预留失败、精确 seek 与反向窗口命中，先排除播放环周转对指标的污染。

## 按改动选择真机走查

| 场景 | 内容与判据 |
|---|---|
| 视频与长 GOP | 真实 1–3 源分别查看并排、分割和差异。播放、暂停、跳转和倒退时检查源同步、首步和松手停稳。4K/P010 作为有素材时的专项诊断 |
| 窗口、DPI 与跨屏 | 自然启动、两档尺寸、跨物理屏和 100–200% 缩放。核对裁切、几何、命中、抽屉和焦点。保留[布局证据](ui-layout.md) |
| 键盘、读屏与高对比度 | NVDA 或 Narrator 完成打开、播放、切对、Wipe、区间和帮助，核对播报与焦点。系统高对比主题中验证语义色、边界和文字 |
| 触摸与手写笔 | 走带、平移和缩放的命中与取消，检查仅依赖悬停的死区 |
| 图片与色彩 | 使用真实素材检查 Alpha、ICC 显示、编辑/对比与读数。SDR/HDR 系统切换、跨屏、睡眠唤醒按[颜色契约](image-color-contract.md)核对状态 |
| SAM2 与记录输出 | 有模型时看软边缘、小目标和旧推理结果抑制，无模型时验证能力降级。用实际任务复核记录恢复、保存目标保护和导出读回 |
| 解压与 Explorer | 对同一份交付 ZIP 执行[发布清单](release-checklist.md)，在真实桌面核对打开、迁移、注册与卸载 |

发布完成全部适用项。定向修复按[验证范围](../building.md#开发循环与完整验收)选相关场景。
