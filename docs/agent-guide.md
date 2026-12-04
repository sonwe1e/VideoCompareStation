# Agent 快速定位指南

先看 `git status --short`、HEAD 和相关 diff，再读[产品工作流](product/visual-review.md)、
[当前问题](engineering/visual-review-backlog.md)和关联[决策](engineering/decision-register.md)。
[仓库与功能地图](architecture/repository-map.md)负责模块归属和完整调用路径。

## 从现象找入口

| 现象 | 先看代码 |验证入口 |
|---|---|---|
| 掉帧、速度不准或长时间不呈现 | `PlaybackCoordinator` 的目标时钟与呈现 ACK，`SourceDecodeActor` 与 `SoftwareDecoder`，按 [trace](engineering/trace-schema.md) 区分解码和呈现阶段 | `PlaybackCoordinatorTests`、`SoftwareDecoderTests`、硬件门禁 |
| 定位、逐帧、长按走带或松手后继续走 | `ReviewActions.qml`、`TimelineTracks.qml` → `ReviewController`、`JogStateMachine` → `PlaybackCoordinator` | `JogStateMachineTests`、`JogKeyHandlerTests`、`ui.player_osc`、主窗走带契约 |
| 缩略图出错或更新了旧帧 | `PreviewThumbnailService` → `PreviewThumbnailController` → `TimelineThumbnailCache.qml` | `PreviewThumbnailServiceTests`、`PreviewThumbnailControllerTests`、`tst_timeline_thumbnail_cache.qml` |
| 换比较对、源或任务后位置错误 | `ComparisonSelection` 和 `PlaybackCoordinator`，`VideoTaskHost` 与 `Main.qml` 的切换恢复 | [对齐](alignment.md)、[视频任务](plans/video-task-tabs-design.md)、`PlaybackCoordinatorTests`、`VideoTaskHostTests` |
| 侧栏选中、历史或换项播放错误 | `VideoFolderModel` → `ReviewShellController`，`VideoFolderSidebar.qml` 与 `Main.qml` | [侧栏契约](engineering/video-folder-browser.md) |
| 缩放、ROI 或分割线不对 | `ComparisonViewport.qml` → `ComparisonSurface` → `D3d11ComparisonRenderer` | [像素尺度](engineering/viewport-pixel-scale.md)、`ViewportPixelScaleTests`、`MainQmlContractTests` |
| 指标、透明度或颜色不可信 | 视频看 `PairMetricsService` 和 `PixelDifference`，图片看 `StillImageDecoder`、`ImagePairLoader` 与 `ImageReviewController` | [媒体支持](media-support.md)、[颜色契约](engineering/image-color-contract.md)、`ComparisonMetricsTests`、`ImageReviewControllerTests` |
| 保存、恢复或导出出了问题 | `ImageEditController`、`ComparisonExportController`、`IssueLogController`、`ClipExportPlanner` / `ClipExportWriter`、`SampleExportController` | [仓库地图的输出路径](architecture/repository-map.md)、对应控制器、计划器和写入器测试 |

用 `rg --files src tests` 按符号找实际文件。打开 UI 组件所在路径后，再确认主窗、工作区和服务的真实实例。
`Main.qml` 的视频入口是 `PlayerOsc` 和 `CompareModeBar`；图片 loader 由 `src/app/Main.cpp` 注入。

- `ReviewSessionFacade` 组合 playback、comparison 和 shell 三块能力。变更共享属性时沿真实调用者验证。
- 类型化 QML 服务、类型注册、`.qmltypes` 与自建图片 QuickTest runner 的约定见 [ADR 0006](adr/0006-qml-type-registration.md)。
  新增组件要同步登记 qrc，并用主窗契约验证装配。
- 时间线主源、GT 和当前比较对分别归属不同状态。单侧换图调用 `requestReplacePrimary` / `requestReplaceSecondary`，
  新开单图的 `requestOpenPrimary` 会清空 B。
- 图片差异增益只派生显示变体，ICC 转换只改变显示。Alpha、来源数值、解码缓冲和显示像素各有口径。

## 验证与维护

本地构建、定向测试与格式/lint 使用[包装器](building.md#开发循环与完整验收)。
先核对 CTest 注册名和实际数量。涉及样式、布局、弹窗或 DPI 的命名组使用 `-FullMatrix`。
性能与真实显示按 [runner](self-hosted-runner.md) 和[证据方法](engineering/reproducible-baseline.md)记录。

维护现行规则时改对应专题，待办更新台账原条目。已经完成的执行批次和替代方案按路径查 Git。
