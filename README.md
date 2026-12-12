# CompareStation

CompareStation 是 Windows 上的静音视觉审查工具。它支持单视频逐帧检查、两到三路视频对比、
单图查看、双图对比和图片轻编辑，适合观察运动连续性、压缩瑕疵、插帧和透明边缘。

## 下载和打开

从 [GitHub Releases](https://github.com/sonwe1e/VideoCompareStation/releases) 下载 Windows x64 ZIP，
解压后运行 `CompareStation.exe`。程序首次启动会为当前用户注册 Explorer 的比较命令。
随包的 `INSTALL.txt` 说明手动注册、移动安装目录后的处理与卸载。

- **视频**支持从文件或目录打开，按帧/时间定位、前后逐帧、长按走带、设置区间与循环。
  多路会话可选择参考源和比较对，并排、拖动分割线或查看差异。
- **图片**支持同目录自然序翻页、双文件夹配对、A/B 切换、分割、淡化、RGB/Alpha 差异及像素取样。
  编辑作用于副本，支持撤销、另存和与原图比较。
- **格式与精度**取决于编码、像素格式和容器。视频接受 H.264、HEVC 和 MPEG-4 Part 2 的 SDR 素材。


## 开发与打包

本地使用 PowerShell 7 和仓库包装器：

```powershell
pwsh tools/build/build.ps1 -Preset dev -Doctor
pwsh tools/build/build.ps1 -Preset dev
pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex 'ui.ImageReviewControllerTests'
```

开发程序位于 `out/build/dev/bin`。本地 ZIP 使用 `pwsh tools/build/build.ps1 -Preset release -Target package` 生成。

修改[代码检查规则](tools/quality/check-code-contracts.ps1)后，可用 `pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex '^quality\.code-contracts$'` 验证。
错误会让质量检查失败，警告供评审时参考。例如，新增后台任务时，应验证播放时钟的归属、任务取消和关闭行为。弹窗自行处理 Esc 时，应验证焦点所在控件收到按键后的实际结果。

新增测试时，按行为选择 CTest 标签，并确认[开发分组](tools/build/test-groups.psd1)能选中它。
CI 根据当前构建的注册清单逐项核对软件回归、硬件、性能、打包和长时间运行测试，无需同步维护测试总数。
本地可运行 `pwsh tools/quality/run-gates.ps1 -Preset dev` 检查格式、QML 和质量脚本。界面检查需要能容纳 1440×900 窗口的屏幕，使用 `-SkipWitness` 可明确跳过这项检查。

## 项目文档

- [贡献约定](AGENTS.md)
- [播放协调、模块边界与测试并行度审计](docs/engineering/architecture-audit.md)
