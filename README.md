<p align="center">
  <img src="assets/logo-filled.png" alt="Graphloom" width="96">
</p>

<h1 align="center">Graphloom</h1>

<p align="center"><strong>🧵 Weave ideas into diagrams, right inside Office.</strong></p>

<p align="center">Word · Excel · PowerPoint | Live preview | SVG / PNG | Source saved with your document</p>

<p align="center"><strong>English</strong> · <a href="README.zh-CN.md">简体中文</a></p>

Create, preview, and re-edit Mermaid diagrams in Word, Excel & PowerPoint on Windows—with source saved in your documents.

Write a few lines of Mermaid beside your document, preview the diagram, and insert it directly into Office. When a plan changes, select the picture, edit its source, and update it in place.

![Graphloom editor and an inserted SVG diagram in Word](docs/images/svg-insertion-word.png)

## Features

### Insert it today. Keep editing tomorrow.

**The diagram's source stays with your document.** Save, close and reopen the file, then select the picture to load its source. Add a step or change a branch and replace the original picture. Both PNG and SVG support re-editing.

![Source and diagram before and after adding a feedback step](docs/images/re-edit.en.svg)

### From an idea to a diagram, in the same window

Code and preview appear side by side. Syntax highlighting, completion, error hints, undo and redo help you refine the result. New to Mermaid? Pick a built-in **Example** and make it your own.

![Illustrated workflow: write source, insert into Office, then select and edit again](docs/images/workflow.en.svg)

Use the same add-in for **Word proposals, Excel analysis notes and PowerPoint presentations**. Diagrams render locally; once installed, the add-in needs no development server.

### Match your document. Keep the detail.

Choose **SVG** for scalable vector graphics or **PNG** for wider compatibility. Insertion preserves the diagram's proportions; zooming the preview also adjusts the insertion size.

Four themes help your diagram fit the document:

![The same flowchart in Default, Forest, Dark and Neutral themes](docs/images/themes.en.svg)

## Make the idea easier to see

Explain a workflow, map an interaction, organize a structure or share a plan. Start with a built-in example and replace its content with yours.

<table>
  <tr>
    <td align="center" width="50%">
      <strong>Flowcharts · Explain steps and decisions</strong><br>
      <img src="docs/images/diagram-flowchart.svg" alt="Request, approval, delivery and revision workflow" width="360">
    </td>
    <td align="center" width="50%">
      <strong>Sequence diagrams · Show interactions</strong><br>
      <img src="docs/images/diagram-sequence.svg" alt="Order interaction between a user, an app and an API" width="360">
    </td>
  </tr>
  <tr>
    <td align="center">
      <strong>Class diagrams · Map object relationships</strong><br>
      <img src="docs/images/diagram-class.png" alt="Class diagram example" width="360">
    </td>
    <td align="center">
      <strong>Gantt charts · Share tasks and schedules</strong><br>
      <img src="docs/images/diagram-gantt.svg" alt="Gantt chart example" width="360">
    </td>
  </tr>
</table>

<details>
<summary>More examples: state, ER, pie and mindmap diagrams</summary>

| State diagrams · Describe lifecycles            | ER diagrams · Organize data                 |
| ----------------------------------------------- | ------------------------------------------- |
| ![State diagram](docs/images/diagram-state.png) | ![ER diagram](docs/images/diagram-er.png)   |
| **Pie charts · Compare proportions**            | **Mindmaps · Explore ideas**                |
| ![Pie chart](docs/images/diagram-pie.png)       | ![Mindmap](docs/images/diagram-mindmap.png) |

</details>

More Mermaid diagram types and the ZenUML extension are included. See the [Mermaid documentation](https://mermaid.js.org/) for syntax.

## Quick Start

For **x86/x64 desktop Office on Windows 10 22H2 or Windows 11**. Verified on real machine Windows 11 with Office 2021 x64.
1. Obtain a `GraphloomSetup-<version>.exe` installer ([build instructions](docs/development.zh-CN.md#打包)), save your documents, close Office, and install.
2. Open a document and choose **Insert → Graphloom → Graphloom**. PowerPoint needs at least one slide.
3. Pick an example or write your code, choose **PNG / SVG**, then click **Insert | Replace**.
4. To make a change, select the picture again, edit its source, and click the same button to update it.

The installer adds WebView2 Runtime if it is missing; the default runtime installation needs internet access. End users do not need Node.js or other developer tools.

### Useful to know

- **Formats**: PNG is the default. SVG requires Office support for SVG pictures; switch to PNG if insertion fails.
- **Re-editing**: Source belongs to the picture in the document. Exported PNG/SVG files do not contain it. Word supports inline pictures, not floating or grouped pictures.
- **Switching content**: Loading an example or another picture replaces the editor text; undo can bring it back. Deselecting a picture makes the next insertion a new diagram.
- **Missing entry point**: Enable **Graphloom** in Office's COM Add-ins manager. If the pane fails to load, reopen it to retry.

For help, [open an issue](https://github.com/siyuhong/Graphloom/issues) with your Office version, bitness and reproduction steps.

## Development

After setting up the development environment, save your documents and close Office:

```powershell
npm ci
npm run start:word
```

Use `start:excel` / `start:ppt` for Excel / PowerPoint. See the [development guide (Chinese)](docs/development.zh-CN.md) for requirements, builds and tests, and the [architecture notes (Chinese)](docs/architecture.zh-CN.md) for source layout and interface contracts.

## Friendly Links

[LINUX DO](https://linux.do/) — Sincere, friendly, united, and professional.

## License

[MIT](LICENSE).
