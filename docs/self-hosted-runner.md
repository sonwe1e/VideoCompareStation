# Windows self-hosted runner

`dvs-gpu` runner 运行手动 Hardware and Performance。常规构建、完整软件回归和 format/lint
在 [GitHub 托管 Windows](engineering/hosted-windows-ci.md) 执行。发布核验同提交的成功硬件运行。

准备 Windows x64、交互式登录、支持 D3D11VA 的 GPU 和物理显示输出。MSVC、CMake 4.4.x、
Ninja、LLVM 和 vcpkg 要求见[构建指南](building.md)。运行产物按[真实环境走查](engineering/real-environment-verification.md)记录。

## 固定下载

使用 GitHub Actions runner `2.336.0`：

```text
https://github.com/actions/runner/releases/download/v2.336.0/actions-runner-win-x64-2.336.0.zip
SHA-256 d59123a43003e357b0805b5d0f611d0bd2f65ab67d51bd070dd4e7a0f685c162
```

下载后必须先核对 SHA-256，再解压到仅供此仓库使用的目录，例如
`G:\GitHubActions\Toy-runner`。注册 token 通过仓库 API 临时生成，有效期短，不写入
仓库、脚本或日志：

```powershell
$runnerRoot = 'G:\GitHubActions\Toy-runner'
$token = gh api --method POST `
  repos/sonwe1e/VideoCompareStation/actions/runners/registration-token --jq .token

Set-Location $runnerRoot
.\config.cmd --unattended `
  --url https://github.com/sonwe1e/VideoCompareStation `
  --token $token `
  --name Sonwe-RTX4090 `
  --labels dvs-gpu `
  --work _work `
  --replace
```

仓库变量保存非敏感、机器相关的固定路径。使用专用名称，避免
`ilammy/msvc-dev-cmd` 用 Visual Studio 内置 vcpkg 覆盖 `VCPKG_ROOT`：

```text
DVS_VCPKG_ROOT=G:\Workspaces\vcpkg
DVS_PERFORMANCE_FIXTURE_ROOT=G:\GitHubActions\Toy-data\performance
```

`DVS_PERFORMANCE_FIXTURE_ROOT` 指向不受 checkout/clean 影响的素材目录。该目录必须
包含：

```text
gate-1080p60-a.mp4
gate-1080p60-b.mp4
gate-1080p60-diff-b.mp4  # 从 a 生成，中心 25% 注入确定性可见差异
gate-1080p60-diff-b.contract.json
gate-1080p60-c.mp4
gate-1080p60-rot90-a.mp4  # 1080p60, 90-degree presentation metadata
gate-1080p120-a.mp4
gate-1080p120-b.mp4
gate-1080p120-c.mp4
```

Diff 门禁不会使用可能与 A 像素相同的通用 B 素材。首次准备 runner（或替换任意一块素材）用
一个生成器把上面九个文件一次备齐：

```powershell
.\tools\testing\generate-performance-fixtures.ps1 `
  -Ffmpeg C:\ffmpeg\bin\ffmpeg.exe `
  -FixtureRoot $env:DVS_PERFORMANCE_FIXTURE_ROOT
```

它按默认 300 s 加 5 s 余量生成 1080p60/120 的 a/b/c、用 90° 显示矩阵生成 `gate-1080p60-rot90-a.mp4`，
最后调用下面的 diff 生成器做出配对与契约；每个文件都用 ffprobe 核对编码器、画面尺寸、帧率与
帧数，一个检查都没做就拒绝报成功，并写出 `fixtures.manifest.json`（大小、SHA-256、帧数、帧率、
旋转）。清单里的哈希描述**本机这份 FFmpeg 构建**的产物，换构建后重新生成即可；门禁只校验 diff
契约里记录的那几个哈希。

只重建 diff 配对（例如只替换了 `gate-1080p60-a.mp4`）时，单独跑配对生成器：

```powershell
.\tools\testing\generate-performance-diff-fixture.ps1 `
  -Ffmpeg C:\ffmpeg\bin\ffmpeg.exe `
  -FixtureRoot $env:DVS_PERFORMANCE_FIXTURE_ROOT
```

生成器要求输入和输出均为同 codec、pixel format、frame count 的 1920x1080 60 fps
素材，并在 B 的中心 25% 写入白色块。`hardware.diff-2source` 启动前还会核对 contract
中的文件 SHA-256 与两个不同的解码首帧 SHA-256；最终渲染仍必须通过至少 1% 的亮像素
比例门禁。若通过 `-OutputName` 生成额外素材，其 contract 使用相同文件基名；默认门禁仍
只读取上述固定命名配对。生成、探测与首帧哈希均受 `-NativeTimeoutSeconds` 限制，替换
现有配对失败时生成器会回滚视频和 contract，保留上一组可用文件。

4K 不属于活动性能矩阵，runner 不需要 4K fixture。HEVC Main10/P010 与 D3D11VA
零拷贝正确性继续由仓库内的小分辨率 fixture 覆盖。

## 运行方式与安全边界

不要把该 runner 安装成 Windows 服务。D3D11VA、Qt 渲染和可见窗口性能门禁需要当前
用户的交互桌面；服务运行在 Session 0，不能作为这组门禁的可信证据。用户登录后从
runner 目录启动 `run.cmd`，或创建“用户登录时”启动的计划任务。

交互桌面还必须实际挂载由 PCI 显卡驱动的 120 Hz 或更高刷新率显示输出。只挂载
GameViewer、Oray 等虚拟/间接显示适配器时，即使 D3D11VA 解码成功，Qt 的呈现节奏也
不能作为 60/120 FPS 发布证据。工作流会先执行以下 fail-closed 预检：

```powershell
.\tools\testing\test-hardware-runner.ps1 -MinimumRefreshRate 120
```

预检必须输出 `DVS_HARDWARE_RUNNER_READY`。如果提示没有物理 PCI 显示适配器附着到
桌面，应先在本机物理显示输出上登录，或把物理输出加入当前扩展桌面，再启动 runner；
不得通过删除预检、降低刷新率或继续使用纯虚拟桌面来绕过门禁。

硬件性能 workflow 仅接收维护者手动 dispatch。保留这个路由边界，runner 上不保存
GitHub token、签名证书或其他长期密钥。

runner 控制台显示 `Listening for Jobs` 后，GitHub 的 runner API 应显示：

```text
status: online
labels: self-hosted, Windows, X64, dvs-gpu
```

常规 PR checks 全绿后，再手动运行 `Hardware and Performance`。配置和编译仍以 4 核
BelowNormal 低影响配置运行；D3D11VA 硬件和性能 CTest 则以 Normal 优先级、runner 完整
CPU affinity 运行，同时保持 CTest 串行。这样 500 ms cold-seek P95 和 100 ms UI 响应
门槛衡量的是交互式用户环境，而不是后台构建限速造成的调度尖峰。

阻断门槛包含 1、2、3 路 1080p60 各 300 秒及 1、2、3 路 1080p120 各 60 秒。
完整 profile 包括 Wipe、Diff、旋转和模式切换。工作流日志保留 14 天。
