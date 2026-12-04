# Windows 原生 Office 加载项

项目统一采用 C++17 / ATL COM 加载项，使用 WebView2 运行本地 React 编辑器。
同一个安装包为 Windows Word、Excel、PowerPoint 注册 `MermaidOffice.Connect`。
无需 .NET Framework、VSTO、Node.js 或本地 HTTPS 开发服务器。

## 功能范围

- 三宿主共享 Mermaid 编辑、预览、示例、主题、缩放和平移。
- 原生通道提供 PNG 插入、随图保存源码、选择图片后恢复源码、更新图片。
- Word 使用内嵌图片；Excel 使用活动单元格位置上的浮动图片；PPT 使用普通视图的当前幻灯片。
- 更新按新图比例等比缩放至原图占位范围内，避免内容变化后拉伸；Excel/PPT 同时保留位置、旋转、层级，并尝试恢复名称；Excel 保留单元格附着方式。
- 写入前捕获目标，在图片生成结束后检查目标仍存在且源码没有改变。成功写入并读回新图源码后才删除旧图。
- Word/Excel 兼容已有 `Mermaid Diagram` 标题和 `MermaidSource:v1:` JSON 替代文本，包括旧 Word 的原始源码格式。
- PPT 使用 `MERMAID_SOURCE_COUNT` 与从 0 开始的 `MERMAID_SOURCE_n` 标签，200 字符一块的大写 UTF-8 十六进制编码，避免 Office 将标签值转成大写破坏源码。

当前只开放 PNG；SVG 插入尚未迁移到原生通道。旧版 Word SVG 图片仍可读取源码，更新时转为 PNG。
Office.js 入口、网页清单、侧载工具和网站部署配置已移除。编辑器界面仍由本地 React/Mermaid 渲染，所有文档操作均由 C++ 对象模型完成。
编辑器明暗配色跟随 Windows 系统设置，图表主题仍由编辑器菜单单独选择。
组合内图片、Word 浮动图片、PPT 节点/连线转换为原生形状、替换后保留动画/裁剪/超链接均不在本版范围内。
名字恢复和写入后的选图失败不会把已经提交的写入报告为失败，以免诱发重复插入。
Office COM 不提供跨对象事务：极端情况下删除新对象也可能失败，需检查文档中是否残留新图。

## 用户安装

1. 保存文档并关闭 Word、Excel、PowerPoint。
2. 运行 `MermaidOfficeSetup-0.1.0.exe`，按当前用户安装。
3. 安装器检查 WebView2 Runtime；缺少时运行随包携带的微软安装程序。
4. 打开 Office，在 **插入 → Mermaid → Mermaid Editor** 打开编辑器。
5. 插入 PNG；再次选中它，返回窗格或等待约 1.5 秒后编辑源码并更新。

安装位置为 `%LOCALAPPDATA%\Programs\MermaidOffice`。x86 和 x64 DLL 使用各自的 COM 注册表视图；Office 自动加载匹配自己位数的版本，不要求用户判断 Windows/Office 位数。
注册只写当前用户的 `HKCU\Software\Classes` 和 `HKCU\Software\Microsoft\Office\<Host>\Addins`。
用户可在 Windows 已安装应用中卸载。卸载不删除共享 WebView2 Runtime，也不清除用户的 WebView2 数据目录。

系统目标为 Windows 10 22H2 或 Windows 11 的 x86/x64 Office。ARM64 原生 Office、Mac 和网页版不使用此 COM 加载项。
企业策略必须允许此 COM 加载项；当前仓库生成的测试安装包没有产品代码签名证书，正式分发前需要签署 DLL 和安装包。
安装包是当前用户模式，组织的软件安装限制和 WebView2 安装策略仍可能需要管理员处理。

Office 2016 已于 2025-10-14 结束微软支持。它是本项目的兼容目标，不能把本机 Office 2021 的测试结果当成 2016 MSI 的验收结果。

## 构建

开发机需要 Node.js 22.12+、Visual Studio 2022 C++ 工具及 ATL x86/x64、Windows SDK、CMake 3.24+、Ninja。
本项目使用公开的稳定 COM 接口定义和晚绑定对象模型，编译时不需要安装 Office 或 PIA。
打包另外需要 Inno Setup 6。SDK 依赖固定版本并通过 SHA-256 校验；下载内容在 `native/.cache` 中，不提交到 Git。

```powershell
npm ci
npm run build
```

该命令构建本地网页、x86/x64 DLL 和 Runtime 检测程序，并运行 C++ 协议测试。
运行库采用静态链接，WebView2Loader 同样静态链接；用户只需 WebView2 Runtime。
增量开发可以使用：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File native/scripts/build.ps1 -Architecture x64 -SkipUi
npm run build:ui
```

产物：

```text
native/artifacts/
  x86/MermaidOfficeAddin.dll
  x86/MermaidRuntimeProbe.exe
  x64/MermaidOfficeAddin.dll
  x64/MermaidRuntimeProbe.exe
  web/index.html
  web/*.js
```

DLL 通过相邻的 `../web` 目录加载资源。请保留这个目录布局。
如果旧 CMake 缓存错误识别了本地化 MSVC 的 include 前缀，可重新创建该构建目录，或者在 CMake 配置中提供 `MERMAID_SHOWINCLUDES_PREFIX`；脚本在编译前切换 UTF-8 代码页。

## 修改代码后手动测试

首次开发先安装上述构建工具，运行 `npm ci`，并确认已安装待测的桌面 Office 和 WebView2 Runtime。
此开发流程直接注册仓库里的 DLL，无需制作安装包或安装 Inno Setup。

每次修改代码后，先保存文档并关闭 Word、Excel、PowerPoint，再在仓库根目录运行其中一条命令：

```powershell
npm run start:word   # 编译、注册并打开 Word；npm start 效果相同
npm run start:excel  # 编译、注册并打开 Excel
npm run start:ppt    # 编译、注册并打开 PowerPoint
npm run start:all    # 编译、注册并同时打开三个宿主
```

脚本自动查找 Office，读取其位数，构建带源码映射的本地编辑器和对应架构的原生 DLL，运行原生协议测试，检查 WebView2 Runtime，然后按当前用户注册并启动 Office。
Office 窗口会一直保留。新建或打开文档后，从 **插入 → Mermaid → Mermaid Editor** 打开加载项；PowerPoint 需要先创建至少一张幻灯片。
可依次验证编辑、实时预览、插入 PNG、选中图片后再次编辑并替换、保存关闭后重新打开。

已经编译好、只想打开现有产物时使用：

```powershell
npm run start:all -- -SkipBuild
# 等价的单行 PowerShell 命令：
powershell -NoProfile -ExecutionPolicy Bypass -File native/scripts/start-office.ps1 -OfficeHost all -SkipBuild
```

只改了 React/JS，也可以在关闭 Office 后运行 `npm run build:dev`，再运行带 `-SkipBuild` 的启动命令。
改了 C++ 则重新运行普通启动命令，原生部分会增量编译。此流程不启用热更新；下次测试前必须关闭所有 Office，脚本发现残留进程时会停止并提示，不会强制结束进程。
VS Code 的“运行任务”也提供三个单独启动任务和一个全部启动任务；C++ 调试使用 **Native Office** 配置附加到对应进程。

开发注册会将相同位数的 `MermaidOffice.Connect` 指向本仓库 `native/artifacts` 中的 DLL，网页从相邻的 `web` 目录加载。此前安装的版本会被这个开发版本替代加载；移动或删除仓库后，需要重新注册。
要恢复使用安装版，关闭 Office 后重新运行安装器。若“插入”中没有按钮，在 **文件 → 选项 → 加载项 → 管理：COM 加载项 → 转到** 中检查是否启用了 **Mermaid Editor**；若它在“禁用项目”中，需先重新启用。

## 打包与发布

```powershell
npm run package
# Inno Setup 不在标准目录时：
powershell -NoProfile -ExecutionPolicy Bypass -File native/scripts/package.ps1 `
  -InnoCompiler 'C:\Tools\Inno Setup 6\ISCC.exe'
```

默认从微软下载 Evergreen Bootstrapper，并校验 Authenticode 签名及 Microsoft 发布者。
安装时仅缺少运行时的用户需要联网。网页、Mermaid 和源码读写均在本地运行。

离线分发时，从微软取得对应操作系统架构的 Evergreen Standalone Installer，通过 `-OfflineRuntime` 传入。
完整离线运行时安装器有 x86/x64 之分；不要把只含 x64 运行时的安装包宣传为适用于 32 位 Windows。

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File native/scripts/package.ps1 `
  -OfflineRuntime 'C:\Downloads\MicrosoftEdgeWebView2RuntimeInstallerX64.exe'
```

输出为 `native/artifacts/installer/MermaidOfficeSetup-0.1.0.exe`。
发布时更新 CMake、安装器中的产品版本，使用组织证书签署 DLL，然后打包并签署安装器。
不要上传临时测试文档、浏览器用户数据或本机账户截图。

## 实现与安全边界

- `src/taskpane/hosts/nativeBridge.js`：协议版本、请求关联、超时、关闭清理。写入超时不自动重试。
- `src/taskpane/hosts/nativeRuntime.js`：只接受带原生标记的 WebView2，校验宿主、协议和 PNG 能力；浏览器预览不启用文档写入。
- `src/native/native.html`：离线网页入口和 CSP，不加载 Office.js。
- `native/src/Addin.cpp`：Office 生命周期、功能区、自定义任务窗格，每个 Office 窗口独立绑定。
- `native/src/BrowserControl.cpp`：ATL ActiveX 控件及 WebView2；仅允许固定本地页面的消息，禁止外部导航、子框架、弹窗、宿主对象注入和网页权限请求。
- `native/src/OfficeHost.cpp`：三宿主对象模型、源码、目标凭据、插图及更新。
- `native/src/Protocol.cpp`：源码编码、PPT 标签编码、协议与 PNG 校验、一次性凭据。
- `native/installer/MermaidOffice.iss`：当前用户安装、运行时补装、两种位数注册和卸载。

所有 COM 读写在 Office 的 UI/STA 线程执行。消息桥只开放六种固定业务操作，不接受任意 COM 成员名、文件路径或脚本执行请求。
凭据有效期为两分钟，只能使用一次；渲染期间关闭文档、删除对象、移动 Word 图片或更改原源码会拒绝更新。
源码上限为 256 KiB UTF-8，PNG 编码和像素尺寸有独立上限。

## 验证

```powershell
npm test
npm run lint
npm run prettier
npm run build:dev
ctest --test-dir native/build-ninja-x64 --output-on-failure
```

真实 Office 冒烟测试会创建、保存和重新打开测试文档，结束后关闭自身创建的 Office 实例。先关闭待测宿主，防止影响已有工作。
`verify-office.ps1` 用于这个自动测试，窗口快速退出是预期行为；修改代码后留着 Office 手动操作，请使用上面的 `start:*` 命令。

```powershell
npm run test:office
```

测试覆盖 PNG 插入、中文/emoji/制表符/CRLF 源码、选图、替换、占位范围和宽高比保留、重复提交及原图修改/删除后的拒绝、保存重开。
测试文档保存在 `native/artifacts/smoke/<时间>/`。该测试直接调用原生业务层，不替代安装器、功能区和 WebView2 UI 验收。

2026-12-04 已验证：Windows 11、本机 Office Home & Student 2021 x64，构建 `16.0.15128.20246`，三宿主业务闭环通过；x86/x64 编译和协议测试通过。
发布前仍需补充真实 Office 2016 MSI/C2R、32 位 Office、多显示器 DPI、企业策略、无 WebView2 的干净机器与卸载/升级场景的验收。
