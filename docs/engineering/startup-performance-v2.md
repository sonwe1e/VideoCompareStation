# 启动测量与维护

用同一构建类型、素材、显示路径和脚本做同日 A/B。脚本输出原始日志、JSON 和汇总到
`out/startup-measurements/`。环境和身份记录见[证据方法](reproducible-baseline.md)。

## 运行方式

用[包装器](../building.md)构建 Release，在交互桌面关闭已有 CompareStation 实例，避免单实例转发。
分别测空启动和打开素材，交替安排基线与候选的运行顺序。

```powershell
pwsh tools/testing/measure-startup.ps1 -Label nofile -Rounds 5 -Warmup 1
pwsh tools/testing/measure-startup.ps1 -Label onefile -Rounds 5 -Warmup 1 -PostWindowGraceMs 2500 -LaunchArgument 'out/performance/gate-1080p60-a.mp4'
```

替换为本次素材路径。带素材场景给足窗口出现后的观测时间，早期主窗口句柄可能在启动请求之前出现。
使用能正常启动应用的构建或解包目录，本机 `out/verification/` 曾复现启动异常。
每次运行查有效样本数、退出情况与事件缺失。五轮热缓存的 nearest-rank P95 是最大值。
冷启动、远程显示适配器、进程已驻留和不同运行顺序均单独记录。

| 指标 | 读法 |
|---|---|
| 进程到窗口 | 脚本轮询 `MainWindowHandle`，计入 `Start-Process` 开销。窗口在最初阶段可能透明，另看 `window-first-frame`。 |
| QML 与图形装配 | 子进程启用 `DVS_STARTUP_TIMING`。关注 `context-ready → qml-loaded`、`show-enter → sg-initialized`、首帧以及进入 `exec`。 |
| 带文件首帧 | 用同一时钟关联 trace kind 0、4、8，区分请求接受、帧组就绪和提交。结合实际截图或 `window-first-frame` 解释可见性。 |

## 保留的实现与重访条件

- `DesktopApplication` 支持在 worker 预创建 D3D11 设备，适用时在 `show()` 前交给 Qt；未就绪或失败沿原路径。
  WARP 冒烟使用自己的设备策略。保留设备选择、退化、停止和线程所有权测试。
- 原生启动画面覆盖同步 QML 装载及首帧前的空白窗口。首帧交换后撤下；失败、无帧和关闭路径仍须安全收尾。
  浮层不能抢焦点或遮住最终错误提示。
- 2026-11-03 的同机对照从 `bb9ae4f` 起测，`98299b0` 的设备预创建让图形初始化缩短约 170 ms。
  预编译 QML（回退 `8031569`）和 Controls 预热（回退 `4bc941d`）当时无稳定收益。
  目标段主要成本仍在引擎首次实例化与属性缓存。重访前用 profiler 证明当前热点。
- 局部懒加载须检查兄弟锚点、代表项生命周期、弹窗打开和焦点。移除检查器的后续探针没有观察到稳定收益。
  历史对照与否决细节可在本页的 Git 历史中按提交查询。
