<p align="center">
  <img src="assets/logo-filled.png" alt="Mermaid Office" width="120">
</p>

<h1 align="center">Mermaid Office</h1>

**English** | [简体中文](README.zh-CN.md)

A native Windows add-in for Word, Excel and PowerPoint. C++/ATL COM handles Office integration, while WebView2 runs the local React/Mermaid editor with live previews, high-resolution PNG insertion and source stored with each diagram.

This repository maintains one native implementation. It targets x86/x64 desktop Office on Windows; Mac, Office on the web and native ARM64 Office are unsupported. End users do not need Node.js, a development server or an online site.

## Features

- **Native Office integration**: One installer registers Word, Excel and PowerPoint. Open **Insert → Mermaid → Mermaid Editor** to use the pane. See the [native Office guide (Chinese)](docs/native-office.zh-CN.md) for build, installation and verified compatibility details.

- **Multiple diagram types**: Flowcharts, sequence diagrams, class diagrams, state diagrams, ER diagrams, Gantt charts, pie charts, mindmaps, and more.

  <table>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-flowchart.png"><img src="docs/images/diagram-flowchart.png" alt="Flowchart: describing decisions and processing steps" width="300" height="225"></a>
        <br>
        <sub>Flowchart</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-sequence.png"><img src="docs/images/diagram-sequence.png" alt="Sequence diagram: interactions between participants" width="300" height="225"></a>
        <br>
        <sub>Sequence diagram</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-class.png"><img src="docs/images/diagram-class.png" alt="Class diagram: objects, attributes, and methods" width="300" height="225"></a>
        <br>
        <sub>Class diagram</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-state.png"><img src="docs/images/diagram-state.png" alt="State diagram: states and lifecycle transitions" width="300" height="225"></a>
        <br>
        <sub>State diagram</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-er.png"><img src="docs/images/diagram-er.png" alt="ER diagram: data entities and relationships" width="300" height="225"></a>
        <br>
        <sub>ER diagram</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-gantt.png"><img src="docs/images/diagram-gantt.png" alt="Gantt chart: tasks and project schedule" width="300" height="225"></a>
        <br>
        <sub>Gantt chart</sub>
      </td>
    </tr>
    <tr>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-pie.png"><img src="docs/images/diagram-pie.png" alt="Pie chart: comparing proportions" width="300" height="225"></a>
        <br>
        <sub>Pie chart</sub>
      </td>
      <td align="center" valign="middle" width="50%" height="255">
        <a href="docs/images/diagram-mindmap.png"><img src="docs/images/diagram-mindmap.png" alt="Mindmap: expanding topics and hierarchy" width="300" height="225"></a>
        <br>
        <sub>Mindmap</sub>
      </td>
    </tr>
  </table>

  The syntax supported by this project follows Mermaid 12.3.x. The official ZenUML extension is bundled and registered automatically. See the [Mermaid documentation](https://mermaid.js.org/) for more examples and version-specific limitations.

- **Built-in examples**: **Example** provides 35 diagram examples from the same sources as [Mermaid Live Editor](https://mermaid-live.nodejs.cn/edit): one default per diagram type from `@mermaid-js/examples`, plus ZenUML's **Order Service**. Common types appear first and the rest are sorted by name in a scrollable menu. Examples are bundled locally and selecting one replaces the current editor text.

- **Rich editing experience**: Mermaid syntax highlighting, keyword completion, code folding, inline syntax diagnostics, and line wrapping. Flowcharts, sequence diagrams, mindmaps, pie charts, journeys, requirement diagrams, and Gantt charts are fully highlighted by the upstream grammar; the remaining diagram types use a lighter lexical highlighter that follows the detected diagram type.
- **Live preview**: See the rendered diagram while you edit. Zoom with the mouse wheel or the zoom buttons, reset the view, and drag to pan around larger diagrams.
- **Theme selection**: Switch between the default, forest, dark, and neutral Mermaid themes.
- **High-quality output**: Insert high-resolution PNGs, sized to the host page or slide while preserving aspect ratio. SVG insertion is not currently available.
- **Shared re-editing**: Select a Mermaid image to restore its source and replace it. Existing Word image metadata remains readable; replacing a legacy SVG produces a PNG. Your draft is saved while editing pictures and restored when selecting other content. Switching pictures discards unsaved edits to the previous picture.

## Quick Start

1. Save your documents and close Word, Excel and PowerPoint.
2. Run the built or published `MermaidOfficeSetup-0.1.0.exe` to install for the current user.
3. Open Office and choose **Insert → Mermaid → Mermaid Editor**.
4. Edit and preview a diagram, then click **Insert | Replace PNG**.
5. Select the image again and return to the pane, or wait about 1.5 seconds, to edit and replace it.

The installer includes x86/x64 DLLs and installs WebView2 Runtime if it is missing. The default runtime bootstrapper requires internet access; see the [native guide](docs/native-office.zh-CN.md) for offline packaging.

## Developer Guide

Requirements: Windows, Node.js 22.12+, Visual Studio 2022 C++ tools and ATL for x86/x64, Windows SDK, CMake 3.24+ and Ninja. Packaging also requires Inno Setup 6.

For development, run `npm ci` once, save your documents and close all Office applications, then run `npm run start:word`, `npm run start:excel`, `npm run start:ppt` or `npm run start:all`.
These commands build the current code, register the DLL from this checkout for the current user, and leave Office open for manual testing. Create a document and choose **Insert → Mermaid → Mermaid Editor**. No installer is needed for each edit; see the [manual testing guide (Chinese)](docs/native-office.zh-CN.md#修改代码后手动测试).

To create a distribution installer:

```powershell
npm ci
npm run build
npm run package
```

`build` builds the local editor, both DLL architectures and runtime probes, and runs the native protocol tests.
`package` creates `native/artifacts/installer/MermaidOfficeSetup-0.1.0.exe`.
For distribution, sign the DLLs before packaging, then sign the installer.

| Command | Purpose |
| --- | --- |
| `npm start` / `npm run start:word` | Build, register the development add-in and leave Word open |
| `npm run start:excel` / `npm run start:ppt` / `npm run start:all` | Start Excel, PowerPoint or all three with the development add-in |
| `npm run start:all -- -SkipBuild` | Register and open an existing build; close Office first |
| `npm run build:ui` | Build the production editor into `native/artifacts/web` |
| `npm run build:dev` / `npm run watch` | Build the local editor with source maps |
| `npm run dev-server` | Preview at `http://127.0.0.1:3000`; document operations require the native host |
| `npm run lint` / `npm run prettier` | Static checks and formatting |
| `npm test` | Bridge, initialization and insertion regression tests |
| `npm run test:office` | Automatically create and save test documents, then close the test instances; close the applications first |

The development commands point Office at this checkout. To restore an installed copy, close Office and rerun its installer. To debug, select the **Native Office** configuration in VS Code and attach to the relevant Office process. Sources live in `native/src` and `src/taskpane`; see the [native guide](docs/native-office.zh-CN.md) for validation details.

## Troubleshooting and Feedback

- **Mermaid Editor missing from Insert**: Check that **Mermaid Editor** is enabled in Office's COM Add-ins manager, then rerun the installer to repair it.
- **Pane fails to load**: Check WebView2 Runtime and that the installed `web` resources match the DLLs.
- **Browser preview cannot insert**: Open **Mermaid Editor** from the **Insert** tab in desktop Office.

[Open an issue](https://github.com/siyuhong/Mermaid-Word-AddIn/issues) with your Office version, bitness and reproduction steps.

## License

MIT License. See [LICENSE](LICENSE).

Copyright (c) 2026 siyuhong. All rights reserved.
