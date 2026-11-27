# 发布前检查清单（2026-11-28）

这份清单把本会话用代价换来的判据固化成**可执行、可失败**的步骤。每一步都写明**预期输出**——只写"跑一下"的清单会在有人跳过时保持沉默。

## 0. 口径先声明

| 口径 | 数字 | 说明 |
|---|---|---|
| ctest 用例 | **1596** | 测试目标数，**新增一个 CTest 目标才会变** |
| qmltestrunner `Totals`（侧栏） | **42** | 包含 `initTestCase`/`cleanupTestCase` 与数据驱动的每一行；**`function test_` 只有 34 个**，两者不是同一口径 |
| C++ `TEST()` | 181（契约） | 同上 |

> 报告"全量绿"必须写明 **`-TestJobs` 取值**。串行是验收口径，并发只作压力信号。

## 1. 程序集门禁

```powershell
$env:SCCACHE_SERVER_PORT='4260'
pwsh tools/build/build.ps1 -Preset dev -Target format-check
pwsh tools/build/build.ps1 -Preset dev -Target dvs_format_check_qml
pwsh tools/build/build.ps1 -Preset dev -Target dvs_lint_qml
```

预期：三条全部 exit 0。
**QML 门禁 ≠ C++ 门禁**——改了测试文件两边都要跑。

## 2. 全量验收（串行）

```powershell
pwsh tools/build/build.ps1 -Preset dev -Test -TestJobs 1
```

预期：`100% tests passed out of 1596`，exit 0。
若出现失败：**先隔离重跑**，n≥3 后再定性；并发下的红不能当回归。

## 3. 打包与包验证

```powershell
pwsh tools/build/build.ps1 -Preset release
pwsh tools/build/build.ps1 -Preset release -Target package
pwsh tools/release/verify-release-package.ps1
```

预期：`checks=17 failures=0`，末行 `DVS_RELEASE_PACKAGE_CAN_SELF_REGISTER`。

验证器默认取 `out/build/release` 与 `out/package/zip` 中**最新**的包；如果它挑错了对象，新鲜度断言会红而不是静默通过。

## 4. 三个守卫（各自都能失败）

| 守卫 | 打中的反例 |
|---|---|
| `quality.theme-mapping` | 删掉 `Theme.qml` 里任一 `Hc.resolvedColour("<key>"` → 报出键名与 22/21 差额 |
| `check-package-freshness.ps1` | 指向 `out/package/zip/` 的 11-26 旧归档 → `exe_time < 最后 src/ 提交` |
| 契约 `EveryImageViewportIsWiredToItsWorkspaceAndCommandHud` | 删掉一个 `workspace:` 实参 → 该用例红 |

## 5. 明确**未验证**的部分

1. 真实 D3D11VA 硬件渲染（dev preset 按硬件标签排除，本机从未执行也从未跳过）
2. 真实键盘自动重复（加速链是状态机 + 契约断言）
3. 真实 Windows 高对比度主题（22 键映射有单测，未看真实像素）
4. 跨 DPI 切换（本机屏幕在会话中变过 819×614 → 2194×1234@175%，但布局验证只覆盖当时那一个尺寸）

**"全绿"不等于"全部验证过"。** 引用本清单时请连同本节一起引用。

## 6. 五条测量纪律

1. 先证明**探针本身**生效（CRLF 替换会静默失败）
2. 插入点必须在正确作用域（QML `TestCase` 内 / C++ `namespace` 内）
3. 诊断放在**会中止执行的断言之前**（QML `verify()` 失败即中止）
4. 测量布局前**先产生一帧**（`waitForRendering` + `grabImage`）
5. "没渲染帧" + "fixture 泄漏" 制造了多数假缺陷——**先怀疑量具**，并且**断言上线前必须能打中**

## 7. 一次"验错对象"的实例（保留作为警示）

本会话曾多次报告"包检查 15 项 0 失败"，而验证器**默认只搜旧归档目录**，因此验的是 11-26 的包。加入新鲜度断言后立刻变红，才暴露出这个事实。
**教训**：任何"已验证"都要写清**验的是哪个文件**；路径没写，等于没验。
