# 视觉审查问题台账

本页维护仍需行动、决策或补证的事项。默认行为见[产品契约](../product/visual-review.md)，
设计取舍见[决策登记册](decision-register.md)。同一事项更新原条目，关闭时记录提交、可失败的验证和剩余限制。
旧批次日志可在 Git 历史中按本文件路径查阅。

## 待复现与工程改进

| ID | 当前证据与下一步 |
|---|---|
| 三路播放呈现超时 | `0f7af32` 的三路 1080p60 五分钟测试发生过一次 ACK 超时，后续五分钟复测通过。现有追踪可覆盖完整五分钟，WARP 回归已覆盖一次帧邮箱竞争后的主动重绘。再次发生时按最后一个帧组追查发布、绘制、ACK 入队和协调器确认。原始记录 `out/verification/20261130-presentation/`，见[事件定义](trace-schema.md)。 |
| UX-IMG-REDO-01 | `ui.ImageWorkspaceManual` 的重做快捷键曾间歇失败。再次失败先检查键盘焦点与按键是否交付，再区分 QML 路由和编辑控制器。 |
| UX-IMG-COMPACT-ERR-01 | 紧凑错误提示已有固定行高和宽度保护。用真实控制器错误或可注入的错误状态验证带长错误文本时的窄窗边界。 |
| PERF-02 | 稳态前视仍是一帧。若测试更深的前视，先收集恢复期队列、实测速率和 trace kind 11（DecoderReopen），确认增益且未导致重开风暴。 |
| PERF-04 | 发布证据工具还有交错 A/B、物理呈现采样、输入响应覆盖和机器可读对照等缺口。性能运行已输出 `DVS_PERFORMANCE_RESULT`，可复现夹具已生成哈希清单。物理呈现与应用 ACK 分别判读。 |
| CQ-01 / A-01 | `Main.qml` 的菜单、快捷键和拖放仍集中。若继续拆分，先设计组件边界，再验证焦点、现有 `objectName`、主窗装配和启动标志。图片浮层抽离以依赖面与回归收益为依据。公共 QML 服务按功能逐步类型化，见 [ADR 0006](../adr/0006-qml-type-registration.md)。 |

## 已实现但仍有验证缺口

| ID | 现有行为与待验边界 | 入口 |
|---|---|---|
| V-01 / V-02 / EX-01 / EX-02 / PERF-01 | 完整帧组、呈现 ACK、单源相邻帧保留和 CPU 上传等待优化已有代码及回归。2026-11-28 至 12-01 有早期候选的双/三源五分钟硬解数据，另有 H.264 High10 单源软件解码 5 秒实测（`39797a1`，301 帧、0 组丢失）。发布候选仍须绑定本版硬件证据。长 GOP 的缓存分账、软件路径多源和慢设备回退需独立测量。 | [真机走查](real-environment-verification.md)、[性能诊断](maintenance-and-performance.md)、[runner](../self-hosted-runner.md) |
| ENG-01 / ENG-02 | 硬件帧随 D3D11 设备代次失效，测试已覆盖同会话换设备和软件到硬件的恢复。真实 Windows TDR 后 Qt 是否及时提供新设备、恢复后用户能否重新触发播放仍待复核。 | `SoftwareDecoderHardwareTests`、`PlaybackCoordinatorTests` |
| V-03 | 索引、时间和人工锚点均已实现。用 30/60 fps、VFR、非零起始 PTS、偏移及缺帧真实素材核对映射，并确认换 GT 不改变时间线和区间。 | [对齐规则](../alignment.md)、`ComparisonExactnessTests` |
| V-05 / I-02 / COLOR5 | 视频规范化平面、图片探针、ICC 显示转换有契约和夹具。Windows 输出、跨屏、物理色彩和未覆盖的高位深路径仍待核验。 | [媒体支持](../media-support.md)、[颜色契约](image-color-contract.md) |
| V-07 | MAE/PSNR 按视频全帧 RGBA8 RGB 计算，当前帧优先、窗口缓存与指标泳道已接线。用实际素材测窗口吞吐、切对和数值口径。 | [窗口性能](pair-metrics-window-performance.md)、[阈值复用](pair-metrics-threshold-reuse.md) |
| TASK-01 / V04 | 图像及视频任务和临时编辑快照已有回归。真机验证视频切回时延/资源、图片查看与编辑连续操作、多标签以及窄窗和 DPI。 | [视频标签契约](../plans/video-task-tabs-design.md)、`ImageTaskHostTests`、`VideoTaskHostTests` |
| DPI-01 / UX-13 / IMG-08 | 启动尺寸和最小值按屏幕钳制，窄窗切换抽屉并重排控件。验证自然启动、跨屏、100–200% 缩放，以及紧凑浮层、控制可达和真实图片焦点。旧走带目标 ≤120 px 尚无达标证据。 | [界面布局与验证](ui-layout.md)、`ui.layout_metrics`、`ui.MainQmlContractTests` |
| A11Y-01 / DS-01 / DS-02 / DS-03 | 键盘焦点环和时间线帧号已有契约，高对比度已映射表面、文字与分隔线。需用 NVDA/Narrator 和系统高对比主题走查真实界面，另验触摸与手写笔。 | [键盘契约](keyboard-contract.md)、[真机走查](real-environment-verification.md) |
| S03 / EX-05 | SAM2 推理已移入线程池，过期结果按编辑 revision 废弃。真机模型质量、长推理期间结束或切换编辑后的端到端体验待验。 | `ImageEditController`、`ImageEditControllerTests`、D-019 |
| FLOW1 / FLOW2 / E01 / E03 | 问题记录恢复与精确样本已接通。用真实素材完成打开、记录、重开、恢复、导出并独立读回，覆盖清单和恢复失败路径。 | [证据记录方法](reproducible-baseline.md)、`IssueLogController`、`SampleExportController` |
| S-01 / S-02 | 单实例 PID 握手及 Explorer 注册与迁移已有代码。发布候选需在真实桌面验证双击唤起、前台焦点、移动安装目录和卸载选择。 | `StartupRequestBroker`、`FileAssociationRegistration`、[发布清单](release-checklist.md) |
| RELEASE | 软件、解压包、物理显示及硬件证据各自绑定候选提交。干净 Windows 的运行库、媒体、QML 和注册路径按发布清单复核。 | [发布清单](release-checklist.md)、[发布记录](../releases/) |

## 待决定

- D-008 待确认三源默认视图。用真实任务验证固定 GT 切候选与现有多源布局的取舍。
- D-019 和 D-042 分别确认 SAM2 是否随包部署，以及系统高对比度是否接管 A/B 与差异语义色。
- D-047–D-055 涉及两个工作区的顶部身份区、播放信息、检查器、读数区和标签状态。验收覆盖紧凑/高 DPI、多标签、长文件名与编辑态，参见[界面布局](ui-layout.md)。
- 软件解码正式门槛另行评估。目前硬件门禁要求 `all_d3d11va`，软件路径的短测用于诊断。
- 延伸功能和投入条件见[产品路线](../product/roadmap.md)。
