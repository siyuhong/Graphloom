# Graphloom 开发指南

[README](../README.zh-CN.md) · [架构与接口约定](architecture.zh-CN.md)

## 环境与启动

需要 Windows、Node.js 22.12+、Visual Studio 2022 C++/ATL（x86/x64）、Windows SDK、CMake 3.24+ 和 Ninja。构建无需安装 Office；实际调试需要桌面 Office 与 WebView2 Runtime，打包额外需要 Inno Setup 6。

在仓库根目录执行。启动开发版前先保存文档并关闭所有 Office 应用：

```powershell
npm ci
npm run start:word
```

启动脚本自动构建网页和匹配 Office 位数的 DLL，按当前用户注册，并保持 Office 打开供测试。从 **插入 → Graphloom → Graphloom** 打开窗格。开发注册指向本仓库；恢复安装版时，关闭 Office 后重跑安装器。

## 常用命令

| 命令                                                              | 用途                                                      |
| ----------------------------------------------------------------- | --------------------------------------------------------- |
| `npm run start:excel` / `npm run start:ppt` / `npm run start:all` | 启动其他宿主或三者                                        |
| `npm run start:word -- -SkipBuild`                                | 注册并打开已有构建                                        |
| `npm run dev-server`                                              | 在 `http://127.0.0.1:3000` 预览界面，无法读写 Office 文档 |
| `npm run build:ui` / `npm run build:dev`                          | 仅构建生产 / 调试网页                                     |
| `npm run watch`                                                   | 持续编译网页；Office 窗格不自动刷新                       |
| `npm run build`                                                   | 构建网页、x86/x64 原生产物并运行 CTest                    |
| `npm test`                                                        | JavaScript 回归测试                                       |
| `npm run test:office`                                             | 三宿主 PNG/SVG 集成验证                                   |

只改前端时，关闭 Office，运行 `build:dev` 后带 `-SkipBuild` 启动即可。改 C++ 后运行普通启动命令，会增量构建。仅构建一个架构可用：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File native/scripts/build.ps1 -Architecture x64 -SkipUi
```

产物位于 `native/artifacts`，DLL 依赖相邻的 `../web` 网页目录，部署时保持布局。SDK 缓存在 `native/.cache`，无需提交。

## 验证与调试

提交前运行 `npm run lint`、`npm run prettier`、`npm run format:check` 和 `npm test`；原生改动运行 `npm run build`。修改共享宿主代码时再运行三宿主集成验证。

- **真实 UI**：在 Office 窗格验证编辑、实时预览、插入、再次编辑；覆盖 PNG/SVG 互换和保存重开。
- **状态改动**：验证外部源码冲突、快速切换图片、过期异步结果及失败恢复。键盘相关改动还需确认 Delete、剪切和撤销只作用于当前焦点。
- **Office 集成测试**：先构建 x64 测试程序并关闭待测 Office。脚本创建并重开测试文档，完成后关闭自身实例；文档位于 `native/artifacts/smoke`。此测试不替代窗格 UI 和安装器验收。

[CI](../.github/workflows/native-office.yml) 执行静态检查、JavaScript 测试和双架构原生构建/CTest，不运行真实 Office。

[发布工作流](../.github/workflows/release.yml) 由手动触发：从 `native/CMakeLists.txt` 读取版本并校验 `package.json`、`package-lock.json` 一致；若 `v<version>` 标签或 Release 已存在，仅当它指向当前提交时才继续（同名 Release 已存在时覆盖其安装包，标签已存在但 Release 缺失时复用标签），指向其他提交则终止并提示升级版本。随后执行检查、双架构构建/CTest，再用 `-InnoCompiler` 指向已安装的 Inno Setup 目录执行 `npm run package`，最后以该版本创建或更新 GitHub Release。该流程产出未签名的安装包，对外分发前仍需按下文步骤签名 DLL 和安装器。

C++ 调试器可附加到 Office 进程。图片身份问题可在启动前设置 `$env:MERMAID_OFFICE_DIAGNOSTICS = '1'`，日志位于 `%LOCALAPPDATA%\MermaidOfficeAddin\identity.log`；排查后移除变量并重启 Office。截图和日志中的账户信息需打码，不提交测试文档或 WebView2 用户数据。

## 打包

```powershell
npm run package -- -InnoCompiler "C:\Program Files (x86)\Inno Setup 6"
```

`-InnoCompiler` 为必填项，传入 Inno Setup 6 的安装目录即可，脚本会自动拼接 `ISCC.exe`，无需带文件名；脚本不会自动搜索安装位置。默认先完整构建，再生成 `native/artifacts/installer/GraphloomSetup-<version>.exe`。安装包包含两种架构及 WebView2 引导程序，缺少运行时的用户安装时需要联网。打包脚本从 [CMakeLists.txt](../native/CMakeLists.txt) 的 `project(... VERSION ...)` 读取版本并传给安装器；该版本与 `package.json`、`package-lock.json` 的项目版本保持一致。配置中使用 `2.0.0` 这样的数字版本，Git 标签使用 `v2.0.0` 这样的形式。

离线分发可向 [package.ps1](../native/scripts/package.ps1) 传入 `-OfflineRuntimeX86`/`-OfflineRuntimeX64`（微软对应 Windows 设备架构的独立运行时安装器）；只传一个参数时，另一架构的 Windows 会收到明确的安装失败提示。单文件兼容写法 `-OfflineRuntime` 仍可用，但仅适用于在线 bootstrapper 或明确目标设备架构的离线包。安装器按 Windows 架构选择离线安装器，再按 Office 位数校验 WebView2 可用性；未检测到 Office 时按设备架构校验。

正式发布：同步更新 [CMakeLists.txt](../native/CMakeLists.txt)、`package.json` 和 `package-lock.json` 中的项目版本 → 构建并验证 → 签署两种 DLL → `npm run package -- -SkipBuild -InnoCompiler "C:\Program Files (x86)\Inno Setup 6"` → 签署安装器。签署 DLL 后须跳过重建，避免覆盖签名。本地安装默认选当前 CMake 版本的安装包；如需安装其他版本，可用 `native/scripts/install-local.ps1 -InstallerPath <路径>` 显式指定。
