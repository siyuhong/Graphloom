import * as React from "react";
import {
  Field,
  Text,
  Button,
  makeStyles,
  mergeClasses,
  tokens,
  Dropdown,
  Option,
  SplitButton,
  Menu,
  MenuTrigger,
  MenuPopover,
  MenuList,
  MenuItemRadio,
} from "@fluentui/react-components";
// ExternalChange marks the editor updates that @uiw/react-codemirror makes when
// the `value` prop changes, so an example or image overwrite stays its own undo step.
import CodeMirror, { ExternalChange } from "@uiw/react-codemirror";
import mermaidLanguageExtensions, { mermaidCompletion } from "./mermaidLanguage";
import {
  mermaidHighlightStyle,
  mermaidHighlightStyleDark,
  mermaidEditorTheme,
  mermaidEditorThemeDark,
} from "./mermaidHighlightStyle";
import { mermaidLinter } from "./mermaidLinter";
import { autocompletion } from "@codemirror/autocomplete";
import { syntaxHighlighting } from "@codemirror/language";
import { EditorView } from "@codemirror/view";
import { undo, redo, undoDepth, redoDepth, history } from "@codemirror/commands";
import { foldByIndent } from "codemirror-lang-mermaid";
import { insertDiagram } from "../taskpane";
import { observeSelectedImage } from "../hosts/selectionObserver";
import { reconcileSelectedImage } from "../hosts/imageSelection";
import { nativeRequest } from "../hosts/nativeBridge";
import { readSvgGeometry, fitIntoBox } from "../utils/diagramUtils";
import { DIAGRAM_EXAMPLES } from "../utils/diagramExamples";
import { loadMermaidRenderer } from "../utils/mermaidRuntime";
import { isSystemDark, subscribeSystemThemeChange } from "../utils/systemTheme";
import { markStartup } from "../utils/startupPerformance";

import {
  AddRegular,
  SubtractRegular,
  ArrowResetRegular,
  ArrowUndoRegular,
  ArrowRedoRegular,
  CheckmarkFilled,
} from "@fluentui/react-icons";

const DEFAULT_DIAGRAM = DIAGRAM_EXAMPLES[0].code;
const PREVIEW_DEBOUNCE_MS = 200;
const DRAFT_SAVE_DEBOUNCE_MS = 300;
// How long a "no diagram image selected" reading must persist before the loaded
// image is forgotten. The poll can miss the image for one tick while Office is
// busy; reopening the same image would otherwise push a new history event and
// clear the redo branch.
const IMAGE_DESELECT_GRACE_MS = 4000;
const MERMAID_THEMES = [
  { value: "default", label: "Default" },
  { value: "dark", label: "Dark" },
  { value: "forest", label: "Forest" },
  { value: "neutral", label: "Neutral" },
];
const OFFICE_STATUS_MESSAGES = {
  unavailable:
    "Open Graphloom from the Insert tab in Word, Excel or PowerPoint to insert diagrams.",
  error: "Could not connect to Office. Reopen the pane to try again.",
};
const markEditorReady = () => markStartup("editor-ready");

// Mermaid wraps requirement body text at a fixed 30 characters, but draws it
// into a rect whose default width is only 200px. Widen the rect so wrapped
// lines (about 210px at 14px) fit inside the box.
const REQUIREMENT_MIN_RECT_WIDTH = 300;

const MIN_ZOOM = 0.1;
const MAX_ZOOM = 10;
const ZOOM_STEP = 1.2;
const WHEEL_ZOOM_SENSITIVITY = 0.0015;

const createEditorExtensions = (isDark) => [
  mermaidLanguageExtensions,
  autocompletion({
    override: [mermaidCompletion],
    activateOnTyping: true,
    maxRenderedOptions: 10,
  }),
  syntaxHighlighting(isDark ? mermaidHighlightStyleDark : mermaidHighlightStyle),
  isDark ? mermaidEditorThemeDark : mermaidEditorTheme,
  mermaidLinter,
  foldByIndent(),
  EditorView.lineWrapping,
  // Undo groups adjacent edits within ~500ms into one step, which would swallow
  // a draft that an example or image overwrote right after typing. Keeping
  // value-prop overwrites out of that grouping leaves them as a step of their own.
  // minDepth is raised from the default 100 because a full branch drops its
  // oldest step, and for the redo branch that step is the state the current
  // undo series started from.
  history({
    minDepth: 100,
    joinToEvent: (transaction, isAdjacent) => !transaction.annotation(ExternalChange) && isAdjacent,
  }),
];

const EDITOR_BASIC_SETUP = {
  lineNumbers: true,
  foldGutter: true,
  highlightActiveLineGutter: true,
  highlightActiveLine: true,
  syntaxHighlighting: false,
};

const clampZoom = (value) => Math.min(Math.max(value, MIN_ZOOM), MAX_ZOOM);

const getWheelDelta = (event, stage) => {
  const modeMultiplier =
    event.deltaMode === 1 ? 16 : event.deltaMode === 2 ? stage.clientHeight : 1;
  return event.deltaY * modeMultiplier;
};

const useStyles = makeStyles({
  root: {
    display: "flex",
    flexDirection: "column",
    gap: "16px",
    padding: "24px 20px 32px",
    minHeight: "100vh",
    boxSizing: "border-box",
  },
  description: {
    color: tokens.colorNeutralForeground2,
  },
  editorPreview: {
    display: "flex",
    flexDirection: "column",
    gap: "20px",
  },
  editorField: {
    width: "100%",
    boxSizing: "border-box",
  },
  editorHeader: {
    display: "flex",
    flexWrap: "wrap",
    justifyContent: "space-between",
    alignItems: "center",
    gap: "8px",
    marginBottom: "8px",
  },
  editorHeaderLeft: {
    display: "flex",
    alignItems: "center",
    gap: "8px",
    flexWrap: "wrap",
  },
  historyControls: {
    display: "flex",
    gap: "2px",
  },
  historyButton: {
    minWidth: "26px",
    width: "26px",
    height: "26px",
    padding: 0,
    justifyContent: "center",
  },
  dropdownSelector: {
    minWidth: "150px",
    maxWidth: "100%",
  },
  dropdownListbox: {
    maxHeight: "min(300px, 50vh)",
    overflowY: "auto",
    overscrollBehaviorY: "contain",
  },
  dropdownOption: {
    '&[aria-selected="true"], &[aria-checked="true"]': {
      backgroundColor: tokens.colorBrandBackground2,
      color: tokens.colorBrandForeground1,
      fontWeight: tokens.fontWeightSemibold,
    },
    '&[aria-selected="true"]:hover, &[aria-checked="true"]:hover': {
      backgroundColor: tokens.colorBrandBackground2Hover,
    },
  },
  formatMenu: {
    minWidth: "160px",
    border: "none",
    outline: `1px solid ${tokens.colorTransparentStroke}`,
    padding: tokens.spacingHorizontalXS,
  },
  formatOption: {
    alignItems: "center",
    color: tokens.colorNeutralForeground1,
    padding: `${tokens.spacingVerticalSNudge} ${tokens.spacingHorizontalS}`,
    "&:hover": {
      color: tokens.colorNeutralForeground1Hover,
    },
  },
  formatCheckmark: {
    width: "auto",
    height: "auto",
    fontSize: tokens.fontSizeBase400,
    marginTop: 0,
    marginLeft: `calc(${tokens.spacingHorizontalXXS} * -1)`,
    marginRight: tokens.spacingHorizontalXXS,
    "& svg": {
      display: "block",
    },
  },
  formatOptionContent: {
    padding: 0,
  },
  codeMirrorWrapper: {
    border: `1px solid ${tokens.colorNeutralStroke1}`,
    borderRadius: tokens.borderRadiusMedium,
    overflow: "hidden",
    boxSizing: "border-box",
  },
  previewHeader: {
    display: "flex",
    justifyContent: "space-between",
    alignItems: "center",
    marginBottom: "12px",
    gap: "12px",
  },
  previewContainer: {
    position: "relative",
    width: "100%",
    border: `1px solid ${tokens.colorNeutralStroke1}`,
    borderRadius: tokens.borderRadiusMedium,
    backgroundColor: tokens.colorNeutralBackground2,
    minHeight: "240px",
    maxHeight: "400px",
    overflow: "hidden", // Hide scrollbars to manage pan/zoom manually
    boxSizing: "border-box",
    display: "flex", // Use flexbox for layout
    flexDirection: "column", // Stack children vertically
    userSelect: "none",
  },
  previewPlaceholder: {
    position: "absolute",
    inset: 0,
    display: "flex",
    alignItems: "center",
    justifyContent: "center",
    color: tokens.colorNeutralForeground3,
    pointerEvents: "none",
  },
  zoomControlsWrapper: {
    display: "flex",
    justifyContent: "flex-end",
    padding: "8px 16px 0 16px", // Padding at the top of the container
    zIndex: 1,
    backgroundColor: tokens.colorNeutralBackground2, // Ensure background is consistent
  },
  previewDiagramWrapper: {
    flexGrow: 1, // Allow this wrapper to take up remaining space
    overflow: "hidden", // Keep inner content from scrolling the whole container
    padding: "0 16px 16px 16px", // Apply padding here for the diagram content
    display: "flex",
    alignItems: "center",
    justifyContent: "center",
    cursor: "grab",
  },
  zoomControls: {
    display: "flex",
    gap: "4px", // Reduced gap for smaller buttons
    alignItems: "center",
  },
  zoomButton: {
    minWidth: "28px", // Smaller button size
    width: "28px",
    height: "28px",
    padding: 0,
    justifyContent: "center",
  },
  previewContent: {
    width: "100%",
    maxWidth: "100%",
    overflow: "visible",
    boxSizing: "border-box",
    display: "flex",
    alignItems: "center",
    justifyContent: "center",
    "& svg": {
      display: "block",
      maxWidth: "100%",
      height: "auto",
    },
  },
  error: {
    color: tokens.colorPaletteRedForeground1,
    fontWeight: tokens.fontWeightSemibold,
  },
  conflict: {
    display: "flex",
    flexDirection: "column",
    alignItems: "flex-start",
    gap: tokens.spacingVerticalS,
    padding: tokens.spacingVerticalM,
    borderRadius: tokens.borderRadiusMedium,
    backgroundColor: tokens.colorNeutralBackground2,
    color: tokens.colorNeutralForeground1,
  },
  buttonContainer: {
    position: "sticky",
    bottom: "0",
    backgroundColor: tokens.colorNeutralBackground1,
    padding: "16px 0",
    borderTop: `1px solid ${tokens.colorNeutralStroke1}`,
    zIndex: 10,
    display: "flex",
    justifyContent: "flex-end",
    flexWrap: "wrap",
    gap: "8px",
    marginTop: "16px",
  },
  zoomValue: {
    minWidth: "44px",
    textAlign: "center",
    color: tokens.colorNeutralForeground2,
  },
  formatLabel: {
    fontSize: tokens.fontSizeBase100,
    marginLeft: tokens.spacingHorizontalXS,
  },
});

const getErrorMessage = (error, fallback) => {
  if (!error) {
    return fallback;
  }

  if (typeof error === "string") {
    return error;
  }

  if (error?.str) {
    return error.str;
  }

  if (error?.message) {
    return error.message;
  }

  return fallback;
};

const CenteredDropdown = (props) => {
  const styles = useStyles();
  const [open, setOpen] = React.useState(false);
  const listboxRef = React.useRef(null);

  React.useEffect(() => {
    if (!open) {
      return;
    }

    // Wait for Fluent's popup layout and initial focus, then scroll only the
    // listbox so opening a dropdown cannot move the surrounding task pane.
    const centerSelectedOption = () => {
      const listbox = listboxRef.current;
      const selectedOption = listbox?.querySelector('[aria-selected="true"]');
      if (!selectedOption || listbox.scrollHeight <= listbox.clientHeight) {
        return;
      }

      const listboxRect = listbox.getBoundingClientRect();
      const optionRect = selectedOption.getBoundingClientRect();
      listbox.scrollTop +=
        optionRect.top -
        listboxRect.top -
        listbox.clientTop -
        (listbox.clientHeight - optionRect.height) / 2;
    };
    // Positioning can change the popup width and wrap options after it opens.
    const observer = new ResizeObserver(centerSelectedOption);
    const frame = requestAnimationFrame(() => {
      centerSelectedOption();
      if (listboxRef.current) {
        observer.observe(listboxRef.current);
      }
    });

    return () => {
      cancelAnimationFrame(frame);
      observer.disconnect();
    };
  }, [open]);

  return (
    <Dropdown
      {...props}
      className={styles.dropdownSelector}
      listbox={{ className: styles.dropdownListbox, ref: listboxRef }}
      // Only size the width automatically so positioning preserves the list's height limit.
      positioning={{ autoSize: "width" }}
      open={open}
      onOpenChange={(event, data) => setOpen(data.open)}
    />
  );
};

const MermaidEditor = ({
  officeStatus = "connecting",
  officeFormats = ["png"],
  recoveredDraft = null,
}) => {
  const styles = useStyles();
  const isOfficeReady = officeStatus === "ready";
  const [code, setCode] = React.useState(DEFAULT_DIAGRAM);
  const [error, setError] = React.useState("");
  const [renderedDiagram, setRenderedDiagram] = React.useState(null);
  const [hasCompletedInitialRender, setHasCompletedInitialRender] = React.useState(false);
  const [isInserting, setIsInserting] = React.useState(false);
  const [theme, setTheme] = React.useState("default");
  const [format, setFormat] = React.useState("png");
  const codeRef = React.useRef(DEFAULT_DIAGRAM);
  // Two separate facts, because asynchronous selection updates cannot safely merge
  // them: which image the document selection points at (the replace target), and
  // which image's source is already loaded in the editor (overwrite dedup).
  const activeImageRef = React.useRef(null);
  const loadedImageRef = React.useRef(null);
  const [selectionConflict, setSelectionConflict] = React.useState(null);
  const recoveredDraftRef = React.useRef(false);
  const lastImageSeenAtRef = React.useRef(0);
  const editorViewRef = React.useRef(null);
  const [canUndo, setCanUndo] = React.useState(false);
  const [canRedo, setCanRedo] = React.useState(false);
  const [isDragging, setIsDragging] = React.useState(false);
  const [startDragX, setStartDragX] = React.useState(0);
  const [startDragY, setStartDragY] = React.useState(0);
  const [isDarkSystemTheme, setIsDarkSystemTheme] = React.useState(isSystemDark);
  const previewRef = React.useRef(null);
  const previewStageRef = React.useRef(null);
  const previewContainerRef = React.useRef(null);
  const previewAnimationFrameRef = React.useRef(null);
  const zoomLabelRef = React.useRef(null);
  const viewRef = React.useRef({ scale: 1, translationX: 0, translationY: 0 });
  const renderIndexRef = React.useRef(0);
  const renderVersionRef = React.useRef(0);
  const insertionInProgressRef = React.useRef(false);
  const debounceTimerRef = React.useRef(null);
  const immediatePreviewCodeRef = React.useRef(null);

  const isFormatDisabled = isInserting || officeFormats.length < 2;
  const canInsert =
    isOfficeReady &&
    officeFormats.includes(format) &&
    renderedDiagram?.code === code &&
    renderedDiagram?.theme === theme &&
    !selectionConflict &&
    !isInserting;

  React.useEffect(() => {
    if (canInsert) {
      markStartup("insert-enabled");
    }
  }, [canInsert]);

  // Derive selection from the editor so pasting, undoing, and re-editing a Word
  // image stay in sync. Modified code is no longer marked as an exact example.
  const selectedExample = React.useMemo(
    () =>
      DIAGRAM_EXAMPLES.find(
        (example) => example.code.trim() === code.replace(/\r\n?/g, "\n").trim()
      ),
    [code]
  );

  // Overwriting the input (example or selected image) is a normal editor change,
  // so CodeMirror's own history keeps the replaced text one Undo away.
  const historyListener = React.useMemo(
    () =>
      EditorView.updateListener.of((update) => {
        if (!update.docChanged) {
          return;
        }
        const nextUndo = undoDepth(update.state) > 0;
        const nextRedo = redoDepth(update.state) > 0;
        setCanUndo((previous) => (previous === nextUndo ? previous : nextUndo));
        setCanRedo((previous) => (previous === nextRedo ? previous : nextRedo));
      }),
    []
  );

  const editorExtensions = React.useMemo(
    () => [...createEditorExtensions(isDarkSystemTheme), historyListener],
    [isDarkSystemTheme, historyListener]
  );

  const invalidateRenderedDiagram = React.useCallback(() => {
    renderVersionRef.current += 1;
    setRenderedDiagram(null);
  }, []);

  const handleCodeChange = React.useCallback(
    (newCode) => {
      if (newCode === codeRef.current) {
        return;
      }
      codeRef.current = newCode;
      invalidateRenderedDiagram();
      setCode(newCode);
    },
    [invalidateRenderedDiagram]
  );

  // Examples and selected images overwrite the whole input. They are pushed
  // straight into the editor instead of waiting for the controlled `value` prop:
  // that sync sits behind a 200ms typing latch, so an overwrite issued right
  // after typing could land late and be skipped by an Undo made in between.
  // A direct dispatch applies at once and records one history step, which is
  // what makes the overwrite itself undoable (and redoable).
  const overwriteCode = React.useCallback(
    (newCode) => {
      if (newCode === codeRef.current) {
        return;
      }
      codeRef.current = newCode;
      immediatePreviewCodeRef.current = newCode;
      invalidateRenderedDiagram();
      setCode(newCode);
      const view = editorViewRef.current;
      if (!view) {
        return;
      }
      const currentCode = view.state.doc.toString();
      if (currentCode === newCode) {
        return;
      }
      view.dispatch({
        changes: { from: 0, to: currentCode.length, insert: newCode },
        // Keeps @uiw from echoing this back through onChange, and keeps the step
        // out of the 500ms typing group so Undo reverts the overwrite alone.
        annotations: ExternalChange.of(true),
        selection: { anchor: 0 },
        scrollIntoView: true,
      });
    },
    [invalidateRenderedDiagram]
  );

  const handleEditorCreate = React.useCallback((view) => {
    editorViewRef.current = view;
    markEditorReady();
  }, []);

  // Undo/redo run on CodeMirror's history, which already records the example and
  // image overwrites above as ordinary changes.
  const handleUndo = React.useCallback(() => {
    const view = editorViewRef.current;
    if (view) {
      undo(view);
      view.focus();
    }
  }, []);

  const handleRedo = React.useCallback(() => {
    const view = editorViewRef.current;
    if (view) {
      redo(view);
      view.focus();
    }
  }, []);

  // Selecting a diagram image replaces the input with that image's source. The
  // replacement is unconditional: any typed draft is discarded and stays
  // recoverable through the editor's Undo. Deselecting only drops the replace
  // target so the next insert becomes a new image.
  const applySelectedImage = React.useCallback(
    (image) => {
      if (!image) {
        activeImageRef.current = null;
        setSelectionConflict(null);
        // Keep the baseline through brief selection gaps without resetting undo.
        if (Date.now() - lastImageSeenAtRef.current > IMAGE_DESELECT_GRACE_MS) {
          loadedImageRef.current = null;
        }
        return;
      }
      lastImageSeenAtRef.current = Date.now();
      const next = reconcileSelectedImage(loadedImageRef.current, image, codeRef.current);
      activeImageRef.current = next.activeImage;
      loadedImageRef.current = next.loadedImage;
      setSelectionConflict((current) =>
        current?.id === next.conflict?.id && current?.code === next.conflict?.code
          ? current
          : next.conflict
      );
      if (next.codeToLoad !== undefined) {
        overwriteCode(next.codeToLoad);
        setError("");
      }
    },
    [overwriteCode]
  );

  const clearPreviewAnimationFrame = React.useCallback(() => {
    if (previewAnimationFrameRef.current) {
      cancelAnimationFrame(previewAnimationFrameRef.current);
      previewAnimationFrameRef.current = null;
    }
  }, []);

  const applyView = React.useCallback((nextView) => {
    viewRef.current = nextView;
    if (zoomLabelRef.current) {
      // Update the readout imperatively so wheel zooming never re-renders the
      // editor or CodeMirror.
      zoomLabelRef.current.textContent = `${Math.round(nextView.scale * 100)}%`;
    }
    if (previewRef.current) {
      previewRef.current.style.transform = `translate(${nextView.translationX}px, ${nextView.translationY}px) scale(${nextView.scale})`;
      previewRef.current.style.transformOrigin = "0 0";
    }
  }, []);

  const handleMouseDown = React.useCallback((e) => {
    if (e.button === 0) {
      // Left click
      setIsDragging(true);
      setStartDragX(e.clientX - viewRef.current.translationX);
      setStartDragY(e.clientY - viewRef.current.translationY);
      e.preventDefault();
    }
  }, []);

  const handleMouseMove = React.useCallback(
    (e) => {
      if (isDragging) {
        const { scale: currentScale } = viewRef.current;
        applyView({
          scale: currentScale,
          translationX: e.clientX - startDragX,
          translationY: e.clientY - startDragY,
        });
      }
    },
    [applyView, isDragging, startDragX, startDragY]
  );

  const handleMouseUp = React.useCallback(() => {
    setIsDragging(false);
  }, []);

  const handleMouseLeave = React.useCallback(() => {
    setIsDragging(false);
  }, []);

  const resetView = React.useCallback(() => {
    applyView({ scale: 1, translationX: 0, translationY: 0 });
  }, [applyView]);

  const zoomIn = React.useCallback(() => {
    const current = viewRef.current;
    applyView({ ...current, scale: clampZoom(current.scale * ZOOM_STEP) });
  }, [applyView]);

  const zoomOut = React.useCallback(() => {
    const current = viewRef.current;
    applyView({ ...current, scale: clampZoom(current.scale / ZOOM_STEP) });
  }, [applyView]);

  // Zoom around the pointer so the diagram stays anchored under the cursor.
  // A native non-passive listener is required because React's wheel listener
  // cannot prevent the task pane from scrolling.
  const handleWheel = React.useCallback(
    (event) => {
      const stage = previewStageRef.current;
      const preview = previewRef.current;
      if (!stage || !preview || !preview.querySelector("svg")) {
        return;
      }

      const delta = getWheelDelta(event, stage);
      if (!delta) {
        return;
      }

      event.preventDefault();
      setIsDragging(false);

      const current = viewRef.current;
      const nextScale = clampZoom(current.scale * Math.exp(-delta * WHEEL_ZOOM_SENSITIVITY));
      if (nextScale === current.scale) {
        return;
      }

      // getBoundingClientRect() already includes the current translation and
      // scale, so this converts the pointer into the preview's untransformed
      // coordinate space.
      const rect = preview.getBoundingClientRect();
      const anchorX = (event.clientX - rect.left) / current.scale;
      const anchorY = (event.clientY - rect.top) / current.scale;

      applyView({
        scale: nextScale,
        translationX: current.translationX - anchorX * (nextScale - current.scale),
        translationY: current.translationY - anchorY * (nextScale - current.scale),
      });
    },
    [applyView]
  );

  React.useEffect(() => {
    const stage = previewStageRef.current;
    if (!stage) {
      return undefined;
    }

    stage.addEventListener("wheel", handleWheel, { passive: false });
    return () => {
      stage.removeEventListener("wheel", handleWheel);
    };
  }, [handleWheel]);

  const resetPreviewSizing = React.useCallback(() => {
    clearPreviewAnimationFrame();
    applyView({ scale: 1, translationX: 0, translationY: 0 });

    if (previewRef.current) {
      previewRef.current.style.width = "100%";
      previewRef.current.style.maxWidth = "100%";
      previewRef.current.style.minWidth = "auto";
      previewRef.current.style.display = "";
      previewRef.current.style.justifyContent = "";
      previewRef.current.style.alignItems = "";
      previewRef.current.style.transform = ""; // Clear any existing transform
      previewRef.current.style.transformOrigin = "";
    }

    if (previewContainerRef.current) {
      previewContainerRef.current.scrollTop = 0;
      previewContainerRef.current.scrollLeft = 0;
    }
  }, [applyView, clearPreviewAnimationFrame]);

  const applyPreviewSizing = React.useCallback(() => {
    if (!previewRef.current || !previewStageRef.current) {
      return;
    }

    const svgElement = previewRef.current.querySelector("svg");
    if (!svgElement) {
      resetPreviewSizing();
      return;
    }

    // The SVG already carries explicit pixel dimensions from normalizeSvgSize.
    // Read those once and fit them into the real preview stage. No diagram-type
    // widths and no Word page dimensions are involved here.
    const geometry = readSvgGeometry(svgElement);
    const stage = previewStageRef.current;
    const rect = stage.getBoundingClientRect();
    const computedStyle = window.getComputedStyle(stage);
    const horizontalPadding =
      (parseFloat(computedStyle.paddingLeft) || 0) + (parseFloat(computedStyle.paddingRight) || 0);
    const verticalPadding =
      (parseFloat(computedStyle.paddingTop) || 0) + (parseFloat(computedStyle.paddingBottom) || 0);
    const availableWidth = Math.max(rect.width - horizontalPadding, 1);
    const availableHeight = Math.max(rect.height - verticalPadding, 1);
    // Base scale is the diagram's intrinsic size (1 SVG unit = 1 CSS px).
    // The user-controlled zoom also scales the natural insertion size.
    // Only shrink automatically when the intrinsic size does not fit.
    const fitted = fitIntoBox(
      geometry,
      { width: availableWidth, height: availableHeight },
      { allowUpscale: false }
    );

    previewRef.current.style.width = `${Math.max(1, Math.round(fitted.width))}px`;
    previewRef.current.style.height = `${Math.max(1, Math.round(fitted.height))}px`;
    previewRef.current.style.maxWidth = "100%";
    previewRef.current.style.minWidth = "auto";

    // Keep the intrinsic viewBox; the SVG simply fills the fitted box.
    svgElement.style.width = "100%";
    svgElement.style.height = "100%";
  }, [resetPreviewSizing]);

  const schedulePreviewSizing = React.useCallback(() => {
    clearPreviewAnimationFrame();
    previewAnimationFrameRef.current = requestAnimationFrame(() => {
      applyPreviewSizing();
    });
  }, [applyPreviewSizing, clearPreviewAnimationFrame]);

  React.useLayoutEffect(() => {
    if (hasCompletedInitialRender) {
      // Fit the first SVG before painting it to avoid an oversized preview.
      applyPreviewSizing();
    }
  }, [hasCompletedInitialRender, applyPreviewSizing]);

  // Only content/styling options here. Sizing is decided once by the shared
  // measurement viewport and fitIntoBox, never per diagram type.
  const mermaidConfig = React.useMemo(
    () => ({
      startOnLoad: false,
      securityLevel: "strict",
      suppressErrorRendering: true,
      theme: theme,
      fontFamily: "Arial, sans-serif",
      fontSize: 16,
      flowchart: {
        htmlLabels: true,
        curve: "basis",
      },
      sequence: {
        wrap: true,
        boxMargin: 10,
        boxTextMargin: 5,
        noteMargin: 10,
        messageMargin: 35,
      },
      gantt: {
        titleTopMargin: 25,
        barHeight: 20,
        fontSize: 12,
        sectionFontSize: 12,
        gridLineStartPadding: 35,
        gridLineEndPadding: 35,
        barGap: 4,
        topPadding: 30,
        leftPadding: 50,
        rightPadding: 50,
        bottomPadding: 30,
      },
      pie: {
        textPosition: 0.75,
        pieStrokeWidth: 2,
        pieOuterStrokeWidth: 2,
        pieInnerStrokeWidth: 2,
      },
      journey: {
        boxMargin: 10,
        boxTextMargin: 5,
      },
      // Mermaid wraps requirement body text at 30 characters into a box whose
      // default width is 200px. This only fixes content overflow; it is not
      // part of the preview/insert sizing path.
      requirement: {
        rect_min_width: REQUIREMENT_MIN_RECT_WIDTH,
        rect_min_height: 200,
        rect_padding: 10,
        line_height: 20,
      },
    }),
    [theme]
  );

  React.useEffect(() => {
    let isActive = true;
    const controller = new AbortController();
    const version = renderVersionRef.current;
    setRenderedDiagram(null);

    const renderDiagram = async () => {
      if (!previewRef.current) {
        return;
      }

      try {
        const renderId = `mermaid-diagram-${renderIndexRef.current++}`;
        console.log("Rendering Mermaid diagram with ID:", renderId);
        const { renderMermaidSvg } = await loadMermaidRenderer();
        if (!isActive) return;
        const { svg } = await renderMermaidSvg(renderId, code, mermaidConfig, {
          preview: true,
          signal: controller.signal,
        });
        console.log("Mermaid diagram rendered successfully, SVG length:", svg.length);

        if (!isActive || version !== renderVersionRef.current || !previewRef.current) {
          return;
        }

        previewRef.current.innerHTML = svg;
        markStartup("preview-ready");
        setError("");
        setRenderedDiagram({ svg, code, theme, config: mermaidConfig, version });
        setHasCompletedInitialRender(true);

        schedulePreviewSizing();
      } catch (err) {
        if (!isActive || err?.name === "AbortError" || version !== renderVersionRef.current) {
          return;
        }

        console.error("Mermaid render error:", err);
        if (previewRef.current) {
          previewRef.current.innerHTML = "";
        }
        resetPreviewSizing();

        setError(getErrorMessage(err, "Unable to render the Mermaid preview."));
        setRenderedDiagram(null);
        setHasCompletedInitialRender(true);
      }
    };

    // Complete sources (images/examples) can render now; only typing needs a debounce.
    if (debounceTimerRef.current) {
      clearTimeout(debounceTimerRef.current);
    }

    const immediate = renderIndexRef.current === 0 || immediatePreviewCodeRef.current === code;
    immediatePreviewCodeRef.current = null;
    const initialDelay = immediate ? 0 : PREVIEW_DEBOUNCE_MS;
    debounceTimerRef.current = setTimeout(renderDiagram, initialDelay);

    return () => {
      isActive = false;
      controller.abort();
      if (debounceTimerRef.current) {
        clearTimeout(debounceTimerRef.current);
      }
    };
  }, [code, theme, mermaidConfig, schedulePreviewSizing, resetPreviewSizing]);

  // Resize the existing SVG without re-parsing or replacing the diagram.
  React.useEffect(() => {
    window.addEventListener("resize", schedulePreviewSizing);
    return () => {
      window.removeEventListener("resize", schedulePreviewSizing);
    };
  }, [schedulePreviewSizing]);

  React.useEffect(
    () => () => {
      clearPreviewAnimationFrame();
    },
    [clearPreviewAnimationFrame]
  );

  // A browser retry reuses the native host's in-memory draft. Restore its source
  // baseline too, so a changed document still requires conflict resolution.
  React.useEffect(() => {
    if (!isOfficeReady || recoveredDraftRef.current) return;
    recoveredDraftRef.current = true;
    if (!recoveredDraft || codeRef.current !== DEFAULT_DIAGRAM) return;
    loadedImageRef.current = recoveredDraft.loadedImage;
    lastImageSeenAtRef.current = Date.now();
    overwriteCode(recoveredDraft.code);
    setTheme(recoveredDraft.theme);
    if (officeFormats.includes(recoveredDraft.format)) setFormat(recoveredDraft.format);
  }, [isOfficeReady, recoveredDraft, officeFormats, overwriteCode]);

  React.useEffect(() => {
    if (!isOfficeReady || isInserting) return undefined;
    const timer = setTimeout(() => {
      nativeRequest("saveDraft", {
        code: codeRef.current,
        theme,
        format,
        loadedImage: loadedImageRef.current,
      }).catch(() => {});
    }, DRAFT_SAVE_DEBOUNCE_MS);
    return () => clearTimeout(timer);
  }, [isOfficeReady, isInserting, code, theme, format, selectionConflict]);

  // Restart after insertion (including failures) to read selections missed while
  // rendering/writing, even when focus never leaves the pane.
  React.useEffect(() => {
    if (!isOfficeReady || isInserting) {
      return undefined;
    }
    return observeSelectedImage(applySelectedImage, () => insertionInProgressRef.current);
  }, [isOfficeReady, isInserting, applySelectedImage]);

  // Follow the system theme using the same detection as the Fluent provider.
  React.useEffect(() => {
    setIsDarkSystemTheme(isSystemDark());
    return subscribeSystemThemeChange(() => setIsDarkSystemTheme(isSystemDark()));
  }, [isOfficeReady]);

  const handleThemeChange = (event, data) => {
    const newTheme = data.optionValue || "default";
    if (newTheme !== theme) {
      invalidateRenderedDiagram();
      setTheme(newTheme);
    }
  };

  const handleInsertDiagram = async () => {
    if (
      !canInsert ||
      renderedDiagram.version !== renderVersionRef.current ||
      insertionInProgressRef.current
    ) {
      return;
    }

    const diagram = renderedDiagram;
    const insertOptions = {
      format,
      scale: viewRef.current.scale,
      expectedImage: activeImageRef.current
        ? { id: activeImageRef.current.id, code: activeImageRef.current.originalCode }
        : null,
    };
    insertionInProgressRef.current = true;
    setIsInserting(true);
    const getErrorMessage = (err) => err?.message || "Failed to insert diagram into Office.";

    try {
      setError(""); // Clear any previous errors
      // Insert the exact render shown in the preview, before its display zoom.
      // The shared renderer already converts HTML labels to exportable SVG.
      const inserted = await insertDiagram(diagram.svg, diagram.code, insertOptions);
      // Insertion leaves the image unselected. Drop the replace target so the next
      // click inserts again, but keep the loaded-image memory: the selection poll
      // can still report the just-replaced image and must not reload its old source.
      activeImageRef.current = null;
      loadedImageRef.current = inserted ? { id: inserted.id, code: inserted.code } : null;
      lastImageSeenAtRef.current = Date.now();
      setSelectionConflict(null);
    } catch (err) {
      console.error("Insert diagram error:", err);
      setError(getErrorMessage(err));
    } finally {
      insertionInProgressRef.current = false;
      setIsInserting(false);
    }
  };

  const previewContainerClassName = styles.previewContainer;

  return (
    <section className={styles.root} aria-label="Graphloom">
      <div className={styles.editorPreview}>
        <Field className={styles.editorField}>
          <div className={styles.editorHeader}>
            <div className={styles.editorHeaderLeft}>
              <Text size="300" weight="semibold">
                Mermaid Code
              </Text>
              <div className={styles.historyControls}>
                <Button
                  size="small"
                  appearance="subtle"
                  className={styles.historyButton}
                  onClick={handleUndo}
                  disabled={!canUndo}
                  aria-label="Undo"
                  title="Undo (Ctrl+Z)"
                >
                  <ArrowUndoRegular />
                </Button>
                <Button
                  size="small"
                  appearance="subtle"
                  className={styles.historyButton}
                  onClick={handleRedo}
                  disabled={!canRedo}
                  aria-label="Redo"
                  title="Redo (Ctrl+Y)"
                >
                  <ArrowRedoRegular />
                </Button>
              </div>
            </div>
            <CenteredDropdown
              placeholder="Example"
              aria-label="Example"
              value={selectedExample?.label || ""}
              selectedOptions={selectedExample ? [selectedExample.id] : []}
              onOptionSelect={(event, data) => {
                const example = DIAGRAM_EXAMPLES.find((item) => item.id === data.optionValue);
                if (example) {
                  overwriteCode(example.code);
                }
              }}
            >
              {DIAGRAM_EXAMPLES.map((example) => (
                <Option
                  key={example.id}
                  value={example.id}
                  title={example.title}
                  className={styles.dropdownOption}
                >
                  {example.label}
                </Option>
              ))}
            </CenteredDropdown>
          </div>
          <div className={styles.codeMirrorWrapper}>
            <CodeMirror
              value={code}
              onChange={handleCodeChange}
              onCreateEditor={handleEditorCreate}
              height="260px"
              theme="none"
              extensions={editorExtensions}
              basicSetup={EDITOR_BASIC_SETUP}
            />
          </div>
        </Field>
        <div>
          <div className={styles.previewHeader}>
            <Text size="300" weight="semibold">
              Preview
            </Text>
            <CenteredDropdown
              value={MERMAID_THEMES.find((item) => item.value === theme)?.label || "Default"}
              selectedOptions={[theme]}
              onOptionSelect={handleThemeChange}
              aria-label="Mermaid theme"
            >
              {MERMAID_THEMES.map((item) => (
                <Option key={item.value} value={item.value} className={styles.dropdownOption}>
                  {item.label}
                </Option>
              ))}
            </CenteredDropdown>
          </div>
          <div
            ref={previewContainerRef}
            className={previewContainerClassName}
            aria-busy={!hasCompletedInitialRender}
          >
            {!hasCompletedInitialRender && (
              <Text size="200" className={styles.previewPlaceholder}>
                Your diagram will appear here
              </Text>
            )}
            <div className={styles.zoomControlsWrapper}>
              <div className={styles.zoomControls}>
                {" "}
                {/* Apply zoomControls style here */}
                <Button
                  size="small"
                  className={styles.zoomButton}
                  onClick={zoomIn}
                  aria-label="Zoom In"
                >
                  <AddRegular />
                </Button>
                <Button
                  size="small"
                  className={styles.zoomButton}
                  onClick={zoomOut}
                  aria-label="Zoom Out"
                >
                  <SubtractRegular />
                </Button>
                <Button
                  size="small"
                  className={styles.zoomButton}
                  onClick={resetView}
                  aria-label="Reset View"
                >
                  <ArrowResetRegular />
                </Button>
                <Text ref={zoomLabelRef} size="200" className={styles.zoomValue}>
                  100%
                </Text>
              </div>
            </div>
            <div
              ref={previewStageRef}
              className={styles.previewDiagramWrapper}
              onMouseDown={handleMouseDown}
              onMouseMove={handleMouseMove}
              onMouseUp={handleMouseUp}
              onMouseLeave={handleMouseLeave}
              style={{ cursor: isDragging ? "grabbing" : "grab" }}
            >
              <div ref={previewRef} className={styles.previewContent} />
            </div>
          </div>
        </div>
      </div>
      {!isOfficeReady && officeStatus !== "connecting" && (
        <Text role="status" className={styles.description}>
          {OFFICE_STATUS_MESSAGES[officeStatus]}
        </Text>
      )}
      {selectionConflict && (
        <div role="alert" className={styles.conflict}>
          <Text>
            This diagram changed in the document. Your draft is preserved. Load the document version
            before replacing it, or deselect the diagram to insert your draft separately.
          </Text>
          <Button
            onClick={() => {
              loadedImageRef.current = null;
              applySelectedImage(selectionConflict);
            }}
          >
            Load document version
          </Button>
        </div>
      )}
      <div className={styles.buttonContainer}>
        <Menu
          checkedValues={{ format: [format] }}
          onCheckedValueChange={(event, data) => {
            if (data.name === "format" && data.checkedItems.length) {
              setFormat(data.checkedItems[0]);
            }
          }}
        >
          <MenuTrigger disableButtonEnhancement>
            {(triggerProps) => (
              <SplitButton
                appearance="primary"
                primaryActionButton={{
                  onClick: handleInsertDiagram,
                  disabled: !canInsert,
                  "aria-label": "Insert | Replace",
                  title: `Insert or replace as ${format.toUpperCase()}`,
                }}
                menuButton={{
                  ...triggerProps,
                  disabled: isFormatDisabled,
                  "aria-label": `Insert format: ${format.toUpperCase()}`,
                  title: "Choose PNG or SVG",
                }}
              >
                Insert | Replace
                <span className={styles.formatLabel} aria-hidden="true">
                  {format.toUpperCase()}
                </span>
              </SplitButton>
            )}
          </MenuTrigger>
          <MenuPopover className={styles.formatMenu}>
            <MenuList>
              {["png", "svg"]
                .filter((value) => officeFormats.includes(value))
                .map((value) => (
                  <MenuItemRadio
                    key={value}
                    name="format"
                    value={value}
                    className={mergeClasses(styles.formatOption, styles.dropdownOption)}
                    checkmark={{
                      className: styles.formatCheckmark,
                      children: <CheckmarkFilled />,
                    }}
                    content={{ className: styles.formatOptionContent }}
                  >
                    {value.toUpperCase()}
                  </MenuItemRadio>
                ))}
            </MenuList>
          </MenuPopover>
        </Menu>
      </div>
      {error && (
        <div role="alert" className={styles.error}>
          {error}
        </div>
      )}
    </section>
  );
};

export default MermaidEditor;
