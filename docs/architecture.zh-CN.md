# Graphloom 架构与接口约定

[README](../README.zh-CN.md) · [开发指南](development.zh-CN.md)

Graphloom 使用 C++17 / ATL COM 负责 Office 集成，WebView2 加载本地 React/Mermaid 编辑器。每个 Office 文档窗口绑定独立窗格，所有文档读写在 Office UI/STA 线程完成。

## 从哪里改

| 位置                                                                                                     | 职责                                        |
| -------------------------------------------------------------------------------------------------------- | ------------------------------------------- |
| [src/taskpane/components](../src/taskpane/components)                                                    | 编辑器 UI、语法高亮、补全和诊断             |
| [src/taskpane/hosts](../src/taskpane/hosts)                                                              | 原生桥、选区观察与源码冲突处理              |
| [src/taskpane/utils](../src/taskpane/utils)                                                              | 渲染、示例、尺寸计算和图片导出              |
| [native/src/Addin.cpp](../native/src/Addin.cpp) / [BrowserControl.cpp](../native/src/BrowserControl.cpp) | 生命周期、功能区、窗格、WebView2 与焦点     |
| [native/src/OfficeHost.cpp](../native/src/OfficeHost.cpp) / [Protocol.cpp](../native/src/Protocol.cpp)   | Office 对象模型、插图、源码、协议及目标凭据 |
| [native/scripts](../native/scripts) / [native/installer](../native/installer)                            | 构建、验证、注册和安装                      |

## 三个关键约定

**源码跟随图片。** 三宿主的 PNG/SVG 都使用标题 `Mermaid Diagram`，替代文字为 `MermaidSource:v1:{"code":"..."}`。仅识别此带版本前缀的格式，并保留原始源码字符。源码属于文档图片对象，不嵌入导出的图片文件。

**写入先捕获目标。** 先捕获目标，再渲染图片，最后使用有效期两分钟的一次性凭据提交。提交时复验文档、对象与原源码，超时不自动重试。Word 替换内嵌图片并在失败时尝试恢复；Excel/PowerPoint 验证新图成功后再删旧图。替换使用新图尺寸，Office COM 不提供跨对象事务。

**网页只调用固定业务操作。** 桥接开放 `initialize`、`saveDraft`、`getSelectedImage`、`captureTarget`、`getPageDimensions`、`releaseTarget`、`insertImage`。浏览器预览不启用文档操作，不接受任意 COM 成员、路径或脚本请求。

## 状态与恢复

- 原生层统一检测选区并在快照变化时通知前端：Word、PowerPoint 使用选区事件，Excel 使用 `CommandBars.OnUpdate` 作为快速触发；三个宿主都保留 1.5 秒轮询兜底（订阅失败时改为 200 毫秒轮询）。轮询也检查同一图片的源码变化，Word 的完整源码读取间隔最长为 3 秒。
- 前端仅在初始化、返回窗格及插入结束（包括失败）后补读。隐藏窗格停止原生轮询，后台文档不读取对象模型；Word 编辑器持有焦点时使用缓存，回到文档后刷新。读取或通知失败由原生层重试，恢复时允许重发相同快照。
- 同一图片的文档源码变化时，未修改草稿自动同步；有冲突的本地修改保留并阻止替换。切换图片或示例的文字覆盖可撤销。
- 选图、渲染和 WebView2 重建都要丢弃过期异步结果，关闭后清理订阅与回调。
- 草稿快照仅保存在当前窗格原生内存，供 WebView2 重建恢复；关闭文档或 Office 后释放，不持久化、不重放写入，也不恢复撤销历史。

## 修改时保持的边界

Graphloom 的展示名称与内部兼容标识分开维护。沿用安装器 AppId、COM CLSID/ProgID、`MermaidOfficeAddin.dll` 文件名和安装目录，让已有安装继续使用同一注册身份。WebView2 来源、用户数据目录、诊断环境变量、图片标题 `Mermaid Diagram` 和源码前缀 `MermaidSource:v1:` 也保持稳定；这些标识不随品牌改名，避免影响已有文档和运行环境。

保持本地页面来源校验、CSP、导航限制和桥接白名单。图片在原生层校验：源码上限 256 KiB，SVG 上限 24 MiB，拒绝脚本、DTD 和未转换的 HTML 标签。

SDK 下载校验固定哈希，运行时安装程序校验微软签名；发布 DLL 和安装器需单独签署。协议与焦点测试位于 [native/tests](../native/tests)，前端回归位于 [test](../test)；验证命令见[开发指南](development.zh-CN.md#验证与调试)。
