# 文档导航

| 工作 | 入口 |
|---|---|
| 使用软件和确认范围 | [项目首页](../README.md)、[产品工作流](product/visual-review.md)、[媒体支持](media-support.md) |
| 排查问题和修改代码 | [快速定位](agent-guide.md)、[仓库与功能地图](architecture/repository-map.md)、[架构](architecture.md)、[状态所有权](architecture/state-ownership.md)、[ADR](adr/) |
| 组织协作 | [项目协作约定](engineering/team-charter.md) |
| 查待办、决策或后续方向 | [问题台账](engineering/visual-review-backlog.md)、[决策登记册](engineering/decision-register.md)、[产品路线](product/roadmap.md) |
| 修改界面或输入 | [界面布局](engineering/ui-layout.md)、[键盘契约](engineering/keyboard-contract.md)、[视频任务](plans/video-task-tabs-design.md) |
| 核对比较结果 | [对齐规则](alignment.md)、[颜色契约](engineering/image-color-contract.md)、[像素尺度](engineering/viewport-pixel-scale.md) |
| 构建和验证 | [构建指南](building.md)、[测试环境](engineering/test-environment-separation.md)、[真机走查](engineering/real-environment-verification.md)、[性能诊断](engineering/maintenance-and-performance.md)、[启动测量](engineering/startup-performance-v2.md) |
| 打包或发布 | [发布清单](engineering/release-checklist.md)、[GPU runner](self-hosted-runner.md)、[版本约定](versioning.md)、[发布记录](releases/) |

按[仓库约定](../AGENTS.md)选取验证范围。每个规则在对应契约里维护，其他文档链接到它。
报告当前结果时绑定提交、构建类型、环境和实际用例，历史数字留在各版本发布记录及 Git 历史。

更新文档时同步修复引用。旧版计划和完整日志可通过 `git log -- <路径>` 和
`git show <提交>:<路径>` 查阅。
