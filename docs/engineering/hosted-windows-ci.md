# Windows 云端 CI 与手动物理验收

构建、完整软件回归和 lint 使用 GitHub 托管的 `windows-2022`。
带 GPU 的工作站运行手动硬件与物理显示验收。

## 调度边界

| 入口 | 运行位置 | 范围 |
|---|---|---|
| Build and Test 的 PR、main/dev push、手动运行 | GitHub 托管 Windows；core-linux 仍为 Ubuntu | Debug/Release 完整软件 preset、startup check、core-dev 与 ui-dev |
| Quality 的 PR、main/dev push、手动运行 | GitHub 托管 Windows | 仓库脚本与路由契约、完整 format-check/lint |
| Release 的版本标签 push | GitHub 托管 Windows | 校验版本与提交并运行软件质量；不调度本机硬件、不发布草稿 |
| Hardware and Performance 手动运行 | 带 `dvs-gpu` 标签的交互式 Windows runner | 原有 D3D11VA、像素、物理桌面与性能门禁 |
| Release 手动运行 | GitHub 托管 Windows | 核验先前成功的同提交硬件运行后，执行打包、smoke、soak 并发布草稿 |

硬件 workflow 仅接受 `workflow_dispatch`，移除可被标签发布流程间接调用的 `workflow_call`。
普通软件 job 不含 self-hosted 路由；共享准备 action 还会检查 `RUNNER_ENVIRONMENT`，
误路由到个人电脑时在安装、构建和测试前失败。仅创建 PR 不触发硬件测试。

## 固定工具与依赖缓存

官方 Windows 2022 镜像具备 VS 2022/v143、PowerShell 7、Git LFS 与 Ninja，但预装
CMake/LLVM 版本不满足本项目要求，所以不只替换 `runs-on`。

- 使用隔离 Python 环境安装 CMake 4.4.0、Ninja 1.13.0，不改全局 Python。
- 在临时目录安装 LLVM 19.1.5，执行前验证固定 SHA256；通过 `DVS_LLVM_BIN` 优先发现固定工具，
  避免 CMake 的 VS 搜索提示优先选中预装的另一版本。缓存恢复后仍核对工具版本。
  同时将 `CC`／`CXX` 显式绑定到当前 MSVC x64 环境发现的 `cl.exe`，避免 LLVM 加入 PATH 后
  Ninja 自动选择 GNU 命令行模式的 clang++。项目原有 MSVC/v143/archiver 检查继续生效。
- vcpkg 工具和版本数据库固定检出 `7d1c862c25e1bde631d866d82fdc86213983271c`，放在
  `out/ci/vcpkg`；完整历史用于解析原 registry baseline。原 baseline
  `e6ed7c5be05eaedc2d06ee3e51bd059409429c5e` 与依赖版本均保留。工具检出不等于 registry
  baseline：旧检出的版本数据库不包含 FFmpeg 8.1.2#3，干净环境不能使用它解析现有 overrides。
  准备阶段逐一验证四个 override 存在，不读取个人电脑的仓库变量路径。
  GitHub 的重复仓库目录使 QtDeclarative 的一个生成对象路径达到 261 字符，MSVC 报 C1083。
  因此仅在托管 VM 上将该检出映射到空闲盘符根，验证映射后的 SHA 和代表路径长度，再向
  依赖工具导出短根路径；真实文件和上传日志仍在 `out/ci/vcpkg`，不改变依赖或测试范围。
- 只缓存 vcpkg 二进制 archives，不搬运个人电脑的安装树、CMakeCache 或运行库。
  cache key 包含 MSVC、Windows SDK、manifest、准备脚本身份与构建角色，避免 Release 最先写入的不可变缓存
  挤掉 ui-dev 独有包。允许恢复同编译器的其他 archive 快照，vcpkg 继续按 ABI 验证每个包。
- 首次冷缓存仍需编译 Qt/FFmpeg，因此构建 job 允许 240 分钟；失败保留依赖日志。
  后续利用二进制缓存。缓存缺失时可从固定来源重建，不能改回 self-hosted 作为兜底。
  每个软件 job 在成功或失败后都保存已完成的依赖 archive；后续产品编译或测试失败不会丢掉
  已构建的依赖。未生成 archive 时不写入空缓存，命中同一不可变快照时不重复上传。

软件 workflow 不取消正在运行的批次，以免在依赖编译完成前丢掉冷缓存；同一分支只保留
一个运行中和最新一个待运行批次，过期的待运行批次由 GitHub 替换。代价是新提交可能需要
等待当前批次完成。首次运行仍需完整验收，不因等待较久就在个人电脑补跑。

Windows core-only 是独立托管 job，使用同一固定工具链与依赖缓存，保留完整 core-dev
配置、构建和测试。其 vcpkg 身份、配置调用 trace、CMakeCache 与测试日志独立归档，
便于定位最小配置失败，不把已通过的 Debug/Release 软件回归与 core 依赖配置混为一项。

来源：[Windows 镜像清单](https://github.com/actions/runner-images/blob/main/images/windows/Windows2022-Readme.md)、
[vcpkg 二进制缓存](https://learn.microsoft.com/en-us/vcpkg/reference/binarycaching)、
[LLVM 19.1.5 校验来源](https://github.com/microsoft/winget-pkgs/blob/master/manifests/l/LLVM/LLVM/19.1.5/LLVM.LLVM.installer.yaml)。

## 完整回归与验收证据

常规 CI 直接运行完整 dev/release test preset，使用 `--no-tests=error`，不再拆成仅 unit 和
component/e2e 标签筛选。preset 已有 hardware/performance/packaged/soak 排除保持原样，
软件检查不充当物理 GPU、显示器颜色或真实刷新节奏证据。core-dev/ui-dev 最小配置继续验证。

不全局启用 Qt offscreen 或 software 环境来掩盖 Windows UI 失败。云端普通窗口和软件渲染
测试结果按原规则记录；需要真实显示硬件的项目仍由手动门禁承担。JUnit、CTest 与依赖构建
日志保留 14 天。跳过和未执行不写成通过。

多命令 PowerShell 步骤开启原生命令失败传播，第一条失败立即终止，防止后面的成功命令
掩盖测试失败。云端脚本检查另用两个空命令退出码探针验证此行为，不构建产品。

Quality 的路由契约校验工作流触发、运行位置、完整测试选择、发布的提交身份与缓存失败路径。
构建后核对实际 CTest 清单。需要硬件 VIDEO_SUPPORT 或 D3D11VA 的用例走
`hardware-d3d11`，完整软件套件保留 UI 样式和 DPI。以当前枚举为准。

最小 ui-dev 的源清单只含模型，完整配置包含其适配器和 GUI 源；model-only Qt Core 使用
`thread` feature。源清单与路由守卫会在缺失、空选择或越界时失败。

## 手动硬件和发布步骤

1. 在已登录、有合格物理显示输出的 runner 上准备现有工具链和素材，只有准备手动测试时
   才启动 runner。运行 Hardware and Performance 时选择待发布标签或分支，确认其完整 SHA。
2. 等待该运行完成，保存 run ID；它必须为 `workflow_dispatch`、`completed/success`，
   `head_sha` 必须与发布标签提交完全一致。不同提交的成功结果不能复用。
3. 手动运行 Release，填写现有版本标签 `tag` 与 `hardware_run_id`。发布仍要求标签指向
   当前 main、版本一致、明确 unsigned 范围，以及原有软件/打包/soak 门禁。
4. Release 通过仓库 API 验证指定运行的 workflow 路径、事件、终态、结论和提交身份，
   之后才允许创建草稿。缺少或不匹配的硬件结果会阻止发布，但不会自动启动个人电脑。

发布交付见[打包与发布清单](release-checklist.md)，硬件环境和素材见 [runner 协议](../self-hosted-runner.md)。
