<p align="center">
  <img src="assets/logo-filled.png" alt="Mermaid Office" width="120">
</p>

<h1 align="center">Mermaid Office</h1>

[English](README.md) | **简体中文**

Windows 原生 Word、Excel、PowerPoint 加载项。C++/ATL COM 负责 Office 集成，WebView2 运行本地 React/Mermaid 编辑器，支持实时预览、高清 PNG 插入及随图保存源码。

项目只维护这一套原生方案。支持 Windows x86/x64 桌面 Office；不支持 Mac、网页版或 ARM64 原生 Office。用户安装后无需 Node.js、开发服务器或在线网页。

## 功能特性

- **统一原生集成**：同一个安装包注册 Word、Excel、PowerPoint，从 **插入 → Mermaid → Mermaid Editor** 打开窗格。完整构建、安装和已验证范围见[原生 Office 指南](docs/native-office.zh-CN.md)。

- **支持多种图表**：支持流程图、时序图、类图、状态图、实体关系图、甘特图、饼图、思维导图等。

  <table>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-flowchart.png"><img src="docs/images/diagram-flowchart.png" alt="流程图：描述判断与处理流程" width="300" height="225"></a>
        <br>
        <sub>流程图</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-sequence.png"><img src="docs/images/diagram-sequence.png" alt="时序图：展示参与者之间的交互" width="300" height="225"></a>
        <br>
        <sub>时序图</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-class.png"><img src="docs/images/diagram-class.png" alt="类图：组织对象、属性与方法" width="300" height="225"></a>
        <br>
        <sub>类图</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-state.png"><img src="docs/images/diagram-state.png" alt="状态图：表达状态变化与生命周期" width="300" height="225"></a>
        <br>
        <sub>状态图</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-er.png"><img src="docs/images/diagram-er.png" alt="实体关系图：梳理数据实体与关联" width="300" height="225"></a>
        <br>
        <sub>实体关系图</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-gantt.png"><img src="docs/images/diagram-gantt.png" alt="甘特图：安排任务与项目进度" width="300" height="225"></a>
        <br>
        <sub>甘特图</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-pie.png"><img src="docs/images/diagram-pie.png" alt="饼图：比较各部分所占比例" width="300" height="225"></a>
        <br>
        <sub>饼图</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-mindmap.png"><img src="docs/images/diagram-mindmap.png" alt="思维导图：展开主题与层级结构" width="300" height="225"></a>
        <br>
        <sub>思维导图</sub>
      </td>
    </tr>
  </table>

  语法以本项目依赖的 Mermaid 12.3.x 为准；官方 ZenUML 扩展已内置并自动注册。更多示例和版本限制见 [Mermaid 官方文档](https://mermaid.js.org/)。

- **内置示例**：**Example** 提供与 [Mermaid 在线编辑器](https://mermaid-live.nodejs.cn/edit) 同源的 35 种图表示例：采用 `@mermaid-js/examples` 中各图型的默认示例，并补充 ZenUML 的 **Order Service**。常用图型排在前面，其余按名称排序，菜单支持滚动。示例随加载项打包，加载时无需联网；选择示例会替换编辑器中的当前代码。

- **增强编辑体验**：提供 Mermaid 语法高亮、关键词补全、代码折叠、编辑器内语法诊断和自动换行。流程图、时序图、思维导图、饼图、旅程图、需求图和甘特图由上游语法完整着色；其余图型使用轻量词法高亮，词表随识别出的图型切换。
- **实时预览**：编辑 Mermaid 代码时同步查看渲染结果。支持鼠标滚轮缩放、按钮缩放、重置视图和拖拽平移。
- **主题切换**：支持 default、forest、dark 和 neutral 主题。
- **高质量输出**：插入高清 PNG；按宿主页边距或幻灯片大小等比布局。当前版本不提供 SVG 插入。
- **统一重新编辑**：选中 Mermaid 图片后自动加载源码，修改后替换原图。兼容旧版 Word 图片中的源码元数据，旧 SVG 更新后转为 PNG。编辑图片期间暂存原有草稿，选中其他内容时恢复；切换图片时丢弃上一张图片尚未保存的修改。

## 快速使用

1. 保存文档并关闭 Word、Excel、PowerPoint。
2. 运行构建或发布提供的 `MermaidOfficeSetup-0.1.0.exe`，按当前用户安装。
3. 打开 Office，在 **插入 → Mermaid → Mermaid Editor** 打开编辑器。
4. 编辑代码并预览，点击 **Insert | Replace PNG** 插入。
5. 再次选中图片，返回窗格或等待约 1.5 秒后修改源码并更新。

安装器同时携带 x86/x64 DLL，并在缺少 WebView2 Runtime 时补装。默认运行时引导程序需要联网；离线安装包的制作方法见[原生指南](docs/native-office.zh-CN.md#打包与发布)。

## 开发指南

开发环境：Windows、Node.js 22.12+、Visual Studio 2022 C++ 工具和 ATL x86/x64、Windows SDK、CMake 3.24+、Ninja；打包还需要 Inno Setup 6。

开发时先运行 `npm ci`，保存文档并关闭所有 Office，再运行 `npm run start:word`、`npm run start:excel`、`npm run start:ppt` 或 `npm run start:all`。
命令会编译当前代码、按当前用户注册仓库里的 DLL，并打开对应 Office 留作手动测试。新建文档后，从 **插入 → Mermaid → Mermaid Editor** 打开窗格；无需反复打包。详细步骤见[修改代码后手动测试](docs/native-office.zh-CN.md#修改代码后手动测试)。

生成分发安装包：

```powershell
npm ci
npm run build
npm run package
```

`build` 构建本地编辑器、两种架构的 DLL、运行时检测程序，并运行原生协议测试。
`package` 生成 `native/artifacts/installer/MermaidOfficeSetup-0.1.0.exe`。
发布前先签署 DLL，打包后再签署安装器。

| 命令 | 用途 |
| --- | --- |
| `npm start` / `npm run start:word` | 编译、注册开发版并打开 Word，窗口保持打开 |
| `npm run start:excel` / `npm run start:ppt` / `npm run start:all` | 同样启动 Excel、PowerPoint 或三者 |
| `npm run start:all -- -SkipBuild` | 跳过编译，注册并打开已有开发产物；仍须先关闭 Office |
| `npm run build:ui` | 仅构建生产编辑器到 `native/artifacts/web` |
| `npm run build:dev` / `npm run watch` | 构建带源码映射的本地编辑器 |
| `npm run dev-server` | 在 `http://127.0.0.1:3000` 预览编辑器，文档操作需原生宿主 |
| `npm run lint` / `npm run prettier` | 静态检查和格式化 |
| `npm test` | 原生桥、初始化和插入流程回归测试 |
| `npm run test:office` | 自动创建并保存测试文档，完成后关闭测试实例；运行前关闭待测应用 |

开发启动会让 Office 加载本仓库的产物；要恢复安装版，关闭 Office 后重新运行安装器。开发调试可在 VS Code 中选择 **Native Office** 配置，附加到对应 Office 进程。源码位于 `native/src` 和 `src/taskpane`，完整验证步骤见[原生指南](docs/native-office.zh-CN.md#验证)。

## 问题反馈

- **插入**选项卡中没有 **Mermaid Editor**：检查 Office 的 COM 加载项管理页是否启用了 **Mermaid Editor**，并重新运行安装器修复。
- 窗格无法启动：确认 WebView2 Runtime 已安装，且安装目录中的 `web` 资源与 DLL 保持配套。
- 浏览器预览无法插图：从桌面 Office 的 **插入**选项卡打开 **Mermaid Editor**。

仍未解决时，请[提交 Issue](https://github.com/siyuhong/Mermaid-Word-AddIn/issues)，附上 Office 版本、位数和重现步骤。

## 许可证

MIT License，详见 [LICENSE](LICENSE)。
