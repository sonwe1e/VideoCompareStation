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
  图片扩展名、PNG 精度、TIFF 限制及色彩口径见[媒体支持](docs/media-support.md)。

[产品目标与工作流](docs/product/visual-review.md)记录快捷操作、任务行为和输出边界。

## 开发与打包

本地使用 PowerShell 7 和仓库包装器。工具版本、安装方式和验证范围见[构建指南](docs/building.md)。

```powershell
pwsh tools/build/build.ps1 -Preset dev -Doctor
pwsh tools/build/build.ps1 -Preset dev
pwsh tools/build/build.ps1 -Preset dev -Test -TestRegex 'ui.ImageReviewControllerTests'
```

开发程序位于 `out/build/dev/bin`。本地 ZIP 使用 `pwsh tools/build/build.ps1 -Preset release -Target package` 生成。
路径、包内校验、硬件和物理显示门禁见[打包与发布清单](docs/engineering/release-checklist.md)。

## 项目文档

- [文档导航](docs/README.md)覆盖产品、架构、运行与发布。
- [代码与测试地图](docs/architecture/repository-map.md)按功能定位生产入口和验证入口。
- [贡献约定](AGENTS.md)说明分层、风格、构建和测试约束。
