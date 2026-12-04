# 打包与发布清单

记录候选提交、工作区差异、构建类型、测试结果、实际打开的 ZIP 路径与 SHA-256。
本地体验包与正式发布证据分别记录，正式发布以[版本约定](../versioning.md)和发布工作流为准。

## 构建并校验本地 ZIP

在仓库根目录用 PowerShell 7 执行。软件验收使用串行 CTest，格式和 lint 范围见[构建指南](../building.md#开发循环与完整验收)。

```powershell
pwsh tools/build/build.ps1 -Preset release -Test -TestJobs 1
pwsh tools/build/build.ps1 -Preset release -Target package
pwsh tools/release/verify-release-package.ps1 -ZipPath 'out/build/release/CompareStation-2.7.0-windows-x64.zip'
```

- 把示例中的 ZIP 路径替换为 CPack 输出。构建目标 `package` 写入 `out/build/release/`，
  GitHub 发布用的 `release-zip` preset 写入 `out/package/zip/`。
- CPack 检查 staging 的运行载荷和 CLI 媒体探测。包校验器检查 GUI、Explorer DLL、自注册信息、
  安装入口和新鲜度。本次构建与 ZIP 必须比较二进制字节，完整校验输出 `checks=17 failures=0` 和
  `DVS_RELEASE_PACKAGE_CAN_SELF_REGISTER`。输出 16 项时，核对构建程序路径及时间戳，补做字节核对。
- 本机可在 `out/package/` 下新建目录解压，对其中程序执行 `CompareStationCli.exe --startup-check` 和媒体探测。
  如果诊断目录无法启动，先在交付目录复测同一哈希的包并记录环境差异。对照上一包的文件清单、
  压缩前后大小与新增依赖，遵循[运行载荷规则](../building.md#zip-只打包必要运行时)。
  测试、打包、验包和交付复制使用同一候选，读取交付件确认哈希。

## 正式发布

1. 按 CI 与[硬件 runner 协议](../self-hosted-runner.md)收集同一提交的完整软件、覆盖率和适用性能证据。
   软件结果分别登记通过、失败、跳过和禁用，使用本次 CTest 日志的数量。
2. 在干净 Windows 准备交互桌面，实际解压交付 ZIP，走通 CLI、媒体打开、QML、图形渲染与 Explorer
   注册/迁移/卸载。记录适用的 `packaged-smoke`、`shutdown-soak` 和[真实显示走查](real-environment-verification.md)。
3. 在发布说明里分别写清实际验证、缺少的证据和已知范围。历史版本的例外只适用该次发布。
   发布前读回上传对象及哈希，版本标识、产物和发布说明使用同一候选。
