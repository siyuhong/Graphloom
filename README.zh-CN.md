<p align="center">
  <img src="assets/logo-filled.png" alt="Graphloom" width="96">
</p>

<h1 align="center">Graphloom</h1>

<p align="center"><strong>🧵 把思路织成图，直接写进 Office。</strong></p>

<p align="center">Word · Excel · PowerPoint ｜ 实时预览 ｜ SVG / PNG ｜ 源码随文档保存</p>

<p align="center"><a href="README.md">English</a> · <strong>简体中文</strong></p>

在 Word、Excel、PowerPoint 中编写、预览和插入 Mermaid 图表，源码随文档保存，下次打开还能接着改。适用于 Windows。

写方案、整理流程、制作演示时，在文档旁边写几行 Mermaid，就能生成图表并直接插入。需求变了？选中原图，修改源码，再更新回文档。

![Word 中的 Graphloom 编辑器与已插入的 SVG 图表](docs/images/svg-insertion-word.png)

## 功能亮点

### 插进去的图，下次还能接着改

**源码和图表一起保存在文档里。** 保存、关闭，再次打开文档后，选中图片就能载入源码。增加一个节点、调整一条分支，修改后替换原图；PNG 和 SVG 都支持。

![修改前后的源码与图表对比](docs/images/re-edit.zh-CN.svg)

### 从想法到成图，在同一个窗口完成

编辑区与预览并排显示，边写边看；语法高亮、补全、错误提示和撤销/重做帮助你调整代码。初次使用可以从 **Example** 选择示例开始。

![编写源码、插入 Office、选中后重新编辑的工作流程示意](docs/images/workflow.zh-CN.svg)

同一个加载项可用于 **Word、Excel、PowerPoint**。图表在本地渲染，安装后无需启动开发服务器。

### 配合你的文档风格，清晰呈现

选择 **SVG** 获得可缩放的矢量图，或用 **PNG** 兼顾兼容性。插入时保持图表比例，也可以缩放预览调整插入尺寸。

四种主题可配合不同文档风格：

![同一流程图在 Default、Forest、Dark、Neutral 主题下的效果](docs/images/themes.zh-CN.svg)

## 这些内容，都可以用图讲清楚

流程、交互、结构、计划……从内置示例开始，把代码改成你的内容。

<table>
  <tr>
    <td align="center" width="50%">
      <strong>流程图 · 讲清步骤与决策</strong><br>
      <img src="docs/images/diagram-flowchart.svg" alt="请求提交、审核、交付与修改的流程图" width="360">
    </td>
    <td align="center" width="50%">
      <strong>时序图 · 说明交互过程</strong><br>
      <img src="docs/images/diagram-sequence.svg" alt="用户、应用和 API 的订单交互时序图" width="360">
    </td>
  </tr>
  <tr>
    <td align="center">
      <strong>类图 · 梳理对象关系</strong><br>
      <img src="docs/images/diagram-class.png" alt="类图示例" width="360">
    </td>
    <td align="center">
      <strong>甘特图 · 展示任务与计划</strong><br>
      <img src="docs/images/diagram-gantt.svg" alt="甘特图示例" width="360">
    </td>
  </tr>
</table>

<details>
<summary>更多示例</summary>

| 状态图 · 描述生命周期                    | 实体关系图 · 组织数据                        |
| ---------------------------------------- | -------------------------------------------- |
| ![状态图](docs/images/diagram-state.png) | ![实体关系图](docs/images/diagram-er.png)    |
| **饼图 · 比较占比**                      | **思维导图 · 展开想法**                      |
| ![饼图](docs/images/diagram-pie.png)     | ![思维导图](docs/images/diagram-mindmap.png) |

</details>

支持更多 Mermaid 图型及内置 ZenUML 扩展。语法参考 [Mermaid 文档](https://mermaid.js.org/)。

## 快速使用

适用于 **Windows 10 22H2 / Windows 11 的 x86/x64 桌面 Office**。已实机验证 Windows 11 + Office 2021 x64。

1. 获取 `GraphloomSetup-<version>.exe` 安装包（[源码构建方法](docs/development.zh-CN.md#打包)），保存文档并关闭 Office 后安装。
2. 打开文档，从 **插入 → Graphloom → Graphloom** 打开窗格。PowerPoint 需先有一张幻灯片。
3. 选择示例或输入代码，选好 **PNG / SVG**，点击 **Insert | Replace** 插入。
4. 需要修改时，重新选中图片，编辑源码，再点同一按钮更新。

安装器会补装缺少的 WebView2 Runtime，默认补装过程需要联网。普通使用无需 Node.js 或其他开发工具。

### 使用小提示

- **格式选择**：默认 PNG；SVG 需要 Office 支持 SVG 图片，插入失败时改用 PNG。
- **再次编辑**：源码保存在文档图片中，单独导出的 PNG/SVG 文件不含源码。Word 支持内嵌图片，不支持浮动或组合内图片。
- **切换内容**：加载示例或另一张图片会覆盖编辑器文字，可用撤销取回；取消选图后，下一次插入会创建新图。
- **找不到入口**：在 Office 的 COM 加载项管理页启用 **Graphloom**；窗格加载失败时可重新打开重试。

遇到问题请[提交 Issue](https://github.com/siyuhong/Graphloom/issues)，附上 Office 版本、位数和重现步骤。

## 开发

准备开发环境、保存文档并关闭 Office 后：

```powershell
npm ci
npm run start:word
```

Excel / PowerPoint 使用 `start:excel` / `start:ppt`。环境要求、构建和测试见[开发指南](docs/development.zh-CN.md)，代码结构与接口约定见[架构说明](docs/architecture.zh-CN.md)。

## 友情链接

[LINUX DO](https://linux.do/) — 真诚、友善、团结、专业。

## 许可证

[MIT](LICENSE)。
